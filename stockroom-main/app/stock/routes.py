from datetime import timedelta

from flask import abort, flash, redirect, render_template, request, url_for
from flask_login import current_user, login_required
from sqlalchemy import select
from sqlalchemy.orm import joinedload

from ..decorators import role_required
from ..extensions import db
from ..filters import format_datetime
from ..inventory import (
    StockError,
    crossed_reorder_level,
    low_stock_query,
    record_movement,
    suggested_reorder_qty,
    units_out_by_product,
)
from ..models import MovementType, Product, Role, StockMovement, Supplier, User
from ..utils import csv_response, is_safe_redirect, ist_midnight_utc, parse_date
from . import bp
from .forms import MovementForm


@bp.route("/new", methods=["GET", "POST"])
@login_required
def new_movement():
    allow_adjust = current_user.has_role(Role.MANAGER)
    if request.method == "POST" and request.form.get("kind") == MovementType.ADJUST:
        if not allow_adjust:
            abort(403)

    form = MovementForm(allow_adjust=allow_adjust)
    if request.method == "GET":
        requested = request.args.get("type")
        if requested in dict(form.kind.choices):
            form.kind.data = requested
        form.product_id.data = request.args.get("product", 0, type=int)

    if form.validate_on_submit():
        product = db.session.get(Product, form.product_id.data)
        supplier = (
            db.session.get(Supplier, form.supplier_id.data) if form.supplier_id.data else None
        )
        kind = form.kind.data
        try:
            movement = record_movement(
                product,
                kind,
                form.quantity.data,
                current_user,
                reason=form.reason.data or None,
                reference=form.reference.data if kind == MovementType.IN else None,
                supplier=supplier if kind == MovementType.IN else None,
                note=form.note.data,
            )
        except StockError as exc:
            form.quantity.errors.append(str(exc))
        else:
            flash(
                f"{movement.kind_label} recorded for {product.sku} ({movement.change:+d}). "
                f"Now {movement.qty_after} {product.unit} on hand.",
                "success",
            )
            if crossed_reorder_level(movement):
                state = (
                    "out of stock" if movement.qty_after == 0 else "at or below its reorder level"
                )
                flash(f"{product.name} is now {state}. Consider reordering.", "warning")

            next_url = request.args.get("next")
            if is_safe_redirect(next_url):
                return redirect(next_url)
            return redirect(url_for("stock.new_movement", type=kind))

    return render_template("stock/movement_form.html", form=form)


def _filtered_movements(args):
    stmt = select(StockMovement).options(
        joinedload(StockMovement.product),
        joinedload(StockMovement.user),
        joinedload(StockMovement.supplier),
    )
    date_from, date_to = parse_date(args.get("from")), parse_date(args.get("to"))
    kind = args.get("type", "")
    product_id = args.get("product", type=int)
    user_id = args.get("user", type=int)

    if date_from:
        stmt = stmt.where(StockMovement.created_at >= ist_midnight_utc(date_from))
    if date_to:
        stmt = stmt.where(StockMovement.created_at < ist_midnight_utc(date_to + timedelta(days=1)))
    if kind in MovementType.LABELS:
        stmt = stmt.where(StockMovement.kind == kind)
    if product_id:
        stmt = stmt.where(StockMovement.product_id == product_id)
    if user_id:
        stmt = stmt.where(StockMovement.user_id == user_id)

    stmt = stmt.order_by(StockMovement.created_at.desc(), StockMovement.id.desc())
    filters = {
        "from": date_from.isoformat() if date_from else "",
        "to": date_to.isoformat() if date_to else "",
        "type": kind if kind in MovementType.LABELS else "",
        "product": product_id,
        "user": user_id,
    }
    return stmt, filters


@bp.route("/movements")
@login_required
def movements():
    stmt, filters = _filtered_movements(request.args)
    page = db.paginate(
        stmt,
        page=request.args.get("page", 1, type=int),
        per_page=25,
        error_out=False,
    )
    return render_template(
        "stock/movements.html",
        page=page,
        filters=filters,
        products=db.session.scalars(select(Product).order_by(Product.name)).all(),
        users=db.session.scalars(select(User).order_by(User.full_name)).all(),
    )


@bp.route("/movements.csv")
@role_required(Role.MANAGER)
def export_movements():
    stmt, _ = _filtered_movements(request.args)
    rows = (
        (
            format_datetime(m.created_at, "%Y-%m-%d %H:%M"),
            m.product.sku,
            m.product.name,
            m.kind_label,
            m.change,
            m.qty_before,
            m.qty_after,
            m.reason_label,
            m.reference or "",
            m.supplier.name if m.supplier else "",
            m.user.username,
            m.note,
        )
        for m in db.session.scalars(stmt)
    )
    header = [
        "Time (IST)",
        "SKU",
        "Product",
        "Type",
        "Change",
        "Before",
        "After",
        "Reason",
        "Reference",
        "Supplier",
        "User",
        "Note",
    ]
    return csv_response("stock-movements.csv", header, rows)


@bp.route("/alerts")
@login_required
def alerts():
    products = db.session.scalars(
        low_stock_query().options(joinedload(Product.supplier), joinedload(Product.category))
    ).all()
    demand = units_out_by_product(30, [p.id for p in products])
    items = [
        {
            "product": p,
            "demand": demand.get(p.id, 0),
            "suggested": suggested_reorder_qty(p, demand.get(p.id, 0)),
        }
        for p in products
    ]
    return render_template(
        "stock/alerts.html",
        items=items,
        out_count=sum(1 for p in products if p.quantity == 0),
    )
