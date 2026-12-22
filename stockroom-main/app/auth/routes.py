import math
from datetime import timedelta

from flask import current_app, flash, jsonify, redirect, render_template, request, url_for
from flask_login import current_user, login_required, login_user, logout_user
from sqlalchemy import select
from werkzeug.security import check_password_hash, generate_password_hash

from ..audit import record_audit
from ..extensions import db
from ..models import User, utcnow
from ..utils import is_safe_redirect
from . import bp
from .forms import PASSWORD_HINT, ChangePasswordForm, LoginForm

# Checked against when the username doesn't exist, so a failed login takes
# about as long either way and response timing doesn't reveal valid usernames.
_DUMMY_HASH = generate_password_hash("not-a-real-password")

PASSWORD_CHANGE_ALLOWED = {"auth.change_password", "auth.logout", "static"}


@bp.before_app_request
def require_password_change():
    if (
        current_user.is_authenticated
        and current_user.must_change_password
        and request.endpoint not in PASSWORD_CHANGE_ALLOWED
    ):
        if request.blueprint == "api":
            return jsonify(error="Password change required."), 403
        return redirect(url_for("auth.change_password"))


def _login_error(user, username, password):
    """Check credentials and lockout state. Returns an error message or None."""
    config = current_app.config

    if user is None:
        check_password_hash(_DUMMY_HASH, password)
        record_audit(
            "login.failed",
            target=username,
            username=username,
            details={"reason": "unknown username"},
        )
        return "Invalid username or password."

    if user.is_locked:
        record_audit(
            "login.blocked", target=user.username, user=user, details={"reason": "account locked"}
        )
        minutes = math.ceil((user.locked_until - utcnow()).total_seconds() / 60)
        return (
            "This account is locked after too many failed attempts. "
            f"Try again in {minutes} minute{'s' if minutes != 1 else ''}."
        )

    if not user.check_password(password):
        user.failed_logins += 1
        record_audit(
            "login.failed",
            target=user.username,
            user=user,
            details={"reason": "wrong password", "attempt": user.failed_logins},
        )
        if user.failed_logins >= config["MAX_FAILED_LOGINS"]:
            user.failed_logins = 0
            user.locked_until = utcnow() + timedelta(minutes=config["LOCKOUT_MINUTES"])
            record_audit(
                "account.locked",
                target=user.username,
                user=user,
                details={"minutes": config["LOCKOUT_MINUTES"]},
            )
            return (
                "Too many failed attempts. This account is locked for "
                f"{config['LOCKOUT_MINUTES']} minutes."
            )
        return "Invalid username or password."

    if not user.is_active:
        record_audit(
            "login.failed",
            target=user.username,
            user=user,
            details={"reason": "account deactivated"},
        )
        return "This account has been deactivated. Contact an admin."

    return None


@bp.route("/login", methods=["GET", "POST"])
def login():
    if current_user.is_authenticated:
        return redirect(url_for("dashboard.index"))

    form = LoginForm()
    if form.validate_on_submit():
        username = form.username.data.strip().lower()
        user = db.session.scalar(select(User).where(User.username == username))
        error = _login_error(user, username, form.password.data)
        if error:
            db.session.commit()
            flash(error, "danger")
            return render_template("auth/login.html", form=form), 401

        user.failed_logins = 0
        user.locked_until = None
        user.last_login_at = utcnow()
        record_audit("login.success", target=user.username, user=user)
        db.session.commit()
        login_user(user, remember=form.remember.data)

        if user.must_change_password:
            flash("Set a new password before you continue.", "info")
            return redirect(url_for("auth.change_password"))

        next_url = request.args.get("next")
        if not is_safe_redirect(next_url):
            next_url = url_for("dashboard.index")
        return redirect(next_url)

    return render_template("auth/login.html", form=form)


@bp.route("/logout", methods=["POST"])
@login_required
def logout():
    record_audit("logout", target=current_user.username)
    db.session.commit()
    logout_user()
    flash("You have been signed out.", "info")
    return redirect(url_for("auth.login"))


@bp.route("/account/password", methods=["GET", "POST"])
@login_required
def change_password():
    form = ChangePasswordForm()
    forced = current_user.must_change_password

    if form.validate_on_submit():
        if not current_user.check_password(form.current_password.data):
            form.current_password.errors.append("Current password is incorrect.")
        else:
            current_user.set_password(form.new_password.data)
            current_user.must_change_password = False
            record_audit("password.changed", target=current_user.username)
            db.session.commit()
            flash("Your password has been updated.", "success")
            return redirect(url_for("dashboard.index"))

    return render_template(
        "auth/change_password.html", form=form, forced=forced, hint=PASSWORD_HINT
    )
