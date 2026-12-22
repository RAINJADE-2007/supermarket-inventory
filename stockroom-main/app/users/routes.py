from datetime import timedelta

from flask import abort, flash, redirect, render_template, request, url_for
from flask_login import current_user
from sqlalchemy import func, select

from ..audit import record_audit
from ..auth.forms import PASSWORD_HINT, password_problem
from ..decorators import role_required
from ..extensions import db
from ..models import AuditLog, Role, User
from ..utils import diff_dicts, ist_midnight_utc, parse_date
from . import bp
from .forms import ResetPasswordForm, UserCreateForm, UserEditForm


def _get_user(user_id):
    user = db.session.get(User, user_id)
    if user is None:
        abort(404)
    return user


def _is_last_admin(user):
    """True if removing `user` from the admins would leave no active admin."""
    if not (user.is_admin and user.is_active):
        return False
    others = db.session.scalar(
        select(func.count(User.id)).where(
            User.role == Role.ADMIN, User.is_active.is_(True), User.id != user.id
        )
    )
    return others == 0


@bp.route("/users")
@role_required(Role.ADMIN)
def users():
    people = db.session.scalars(select(User).order_by(User.is_active.desc(), User.full_name)).all()
    return render_template(
        "users/list.html", users=people, reset_form=ResetPasswordForm(), hint=PASSWORD_HINT
    )


@bp.route("/users/new", methods=["GET", "POST"])
@role_required(Role.ADMIN)
def create_user():
    form = UserCreateForm()
    if form.validate_on_submit():
        user = User(
            username=form.username.data,
            full_name=form.full_name.data,
            email=form.email.data or None,
            role=form.role.data,
            must_change_password=True,
        )
        user.set_password(form.password.data)
        db.session.add(user)
        db.session.flush()
        record_audit("user.created", target=user.username, details={"role": user.role})
        db.session.commit()
        flash(
            f"Created {user.username}. They'll be asked to choose their own password "
            "the first time they sign in.",
            "success",
        )
        return redirect(url_for("users.users"))
    return render_template("users/form.html", form=form, user=None, hint=PASSWORD_HINT)


@bp.route("/users/<int:user_id>/edit", methods=["GET", "POST"])
@role_required(Role.ADMIN)
def edit_user(user_id):
    user = _get_user(user_id)
    form = UserEditForm(obj=user)
    if form.validate_on_submit():
        new_role = form.role.data
        if new_role != Role.ADMIN and _is_last_admin(user):
            form.role.errors.append(
                f"{user.username} is the only active admin. Make someone else an admin first."
            )
        else:
            before = {"full_name": user.full_name, "email": user.email, "role": user.role}
            user.full_name = form.full_name.data
            user.email = form.email.data or None
            user.role = new_role
            after = {"full_name": user.full_name, "email": user.email, "role": user.role}
            changes = diff_dicts(before, after)
            if changes:
                record_audit("user.updated", target=user.username, details=changes)
                db.session.commit()
                flash(f"Saved changes to {user.username}.", "success")
            if not current_user.is_admin:
                # An admin who just stepped down can no longer see the Users page.
                return redirect(url_for("dashboard.index"))
            return redirect(url_for("users.users"))
    return render_template("users/form.html", form=form, user=user)


@bp.route("/users/<int:user_id>/toggle-active", methods=["POST"])
@role_required(Role.ADMIN)
def toggle_active(user_id):
    user = _get_user(user_id)
    if user.id == current_user.id:
        flash("You can't deactivate your own account.", "danger")
    elif user.is_active and _is_last_admin(user):
        flash(f"{user.username} is the only active admin and can't be deactivated.", "danger")
    else:
        user.is_active = not user.is_active
        action = "user.activated" if user.is_active else "user.deactivated"
        record_audit(action, target=user.username)
        db.session.commit()
        state = "reactivated" if user.is_active else "deactivated"
        flash(f"{user.username} has been {state}.", "success")
    return redirect(url_for("users.users"))


@bp.route("/users/<int:user_id>/reset-password", methods=["POST"])
@role_required(Role.ADMIN)
def reset_password(user_id):
    user = _get_user(user_id)
    form = ResetPasswordForm()
    if not form.validate_on_submit():
        flash("Enter a temporary password.", "danger")
        return redirect(url_for("users.users"))

    problem = password_problem(form.password.data, user.username)
    if problem:
        flash(f"Password not changed: {problem}", "danger")
        return redirect(url_for("users.users"))

    user.set_password(form.password.data)
    user.must_change_password = True
    user.failed_logins = 0
    user.locked_until = None
    record_audit("user.password_reset", target=user.username)
    db.session.commit()
    flash(
        f"Temporary password set for {user.username}. "
        "They'll have to change it when they next sign in.",
        "success",
    )
    return redirect(url_for("users.users"))


@bp.route("/audit")
@role_required(Role.ADMIN)
def audit_log():
    args = request.args
    action = args.get("action", "")
    user_id = args.get("user", type=int)
    q = args.get("q", "").strip()
    date_from, date_to = parse_date(args.get("from")), parse_date(args.get("to"))

    stmt = select(AuditLog)
    if action:
        # "login" matches login.success, login.failed and login.blocked.
        stmt = stmt.where(
            (AuditLog.action == action) | AuditLog.action.startswith(action + ".", autoescape=True)
        )
    if user_id:
        stmt = stmt.where(AuditLog.user_id == user_id)
    if q:
        stmt = stmt.where(
            AuditLog.target.icontains(q, autoescape=True)
            | AuditLog.username.icontains(q, autoescape=True)
            | AuditLog.ip_address.icontains(q, autoescape=True)
        )
    if date_from:
        stmt = stmt.where(AuditLog.created_at >= ist_midnight_utc(date_from))
    if date_to:
        stmt = stmt.where(AuditLog.created_at < ist_midnight_utc(date_to + timedelta(days=1)))
    stmt = stmt.order_by(AuditLog.created_at.desc(), AuditLog.id.desc())

    page = db.paginate(stmt, page=args.get("page", 1, type=int), per_page=30, error_out=False)
    actions = db.session.scalars(select(AuditLog.action).distinct().order_by(AuditLog.action)).all()
    groups = sorted({a.split(".")[0] for a in actions})
    return render_template(
        "users/audit.html",
        page=page,
        actions=actions,
        groups=groups,
        users=db.session.scalars(select(User).order_by(User.full_name)).all(),
        filters={
            "action": action,
            "user": user_id,
            "q": q,
            "from": date_from.isoformat() if date_from else "",
            "to": date_to.isoformat() if date_to else "",
        },
    )
