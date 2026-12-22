from datetime import timedelta

from flask import abort, current_app, flash, redirect, render_template, request, url_for
from flask_login import current_user, login_required
from sqlalchemy import or_, select
from sqlalchemy.orm import joinedload

from ..audit import record_audit
from ..decorators import role_required
from ..extensions import db
from ..models import Category, Product, Role, StockMovement, Supplier
from ..utils import diff_dicts, ist_midnight_utc, ist_today, to_ist
from . import bp
from .forms import STAFF_EDITABLE, ProductForm

SORT_COLUMNS = {
    "sku": Product.sku,
    "name": Product.name,
    "category": Category.name,
    "qty": Product.quantity,
    "price": Product.selling_price,
    "value": Product.quantity * Product.cost_price,
}

SIMPLE_FIELDS = (
    "sku",
    "name",
    "unit",
    "cost_price",
    "selling_price",
    "reorder_level",
    "location",
    "description",
)

STOCK_FILTERS = {
    "in": Product.quantity > Product.reorder_level,
    "low": (Product.quantity > 0) & (Product.quantity <= Product.reorder_level),
    "out": Product.quantity == 0,
}


def _get_product(product_id):
    product = db.session.get(Product, product_id)
    if product is None:
        abort(404)
    return product


def _snapshot(product):
    """Readable values of the fields we track in the audit log."""
    return {
        "sku": product.sku,
        "name": product.name,
        "category": product.category.name if product.category else None,
        "supplier": product.supplier.name if product.supplier else None,
        "unit": product.unit,
        "cost_price": f"{product.cost_price:.2f}" if product.cost_price is not None else None,
        "selling_price": (
            f"{product.selling_price:.2f}" if product.selling_price is not None else None
        ),
        "reorder_level": product.reorder_level,
        "location": product.location,
        "description": product.description,
    }


def _apply_form(form, product):
    for name in SIMPLE_FIELDS:
        field = getattr(form, name, None)
        if field is not None:
            setattr(product, name, field.data if field.data is not None else "")
    # Looking up the category would otherwise autoflush a half-filled new product.
    with db.session.no_autoflush:
        if form.category_id is not None:
            product.category = db.session.get(Category, form.category_id.data)
        if form.supplier_id is not None:
            supplier_id = form.supplier_id.data
            product.supplier = db.session.get(Supplier, supplier_id) if supplier_id else None


@bp.route("/")
@login_required
def index():
    args = request.args
    q = args.get("q", "").strip()
    category_id = args.get("category", type=int)
    supplier_id = args.get("supplier", type=int)
    status = args.get("status", "")
    sort = args.get("sort", "name")
    direction = args.get("dir", "asc")

    stmt = (
        select(Product)
        .join(Product.category)
        .options(joinedload(Product.category), joinedload(Product.supplier))
    )
    if status == "archived" and current_user.has_role(Role.MANAGER):
        stmt = stmt.where(Product.is_active.is_(False))
    else:
        stmt = stmt.where(Product.is_active.is_(True))
        if status in STOCK_FILTERS:
            stmt = stmt.where(STOCK_FILTERS[status])
    if q:
        stmt = stmt.where(
            or_(
                Product.sku.icontains(q, autoescape=True),
                Product.name.icontains(q, autoescape=True),
            )
        )
    if category_id:
        stmt = stmt.where(Product.category_id == category_id)
    if supplier_id:
        stmt = stmt.where(Product.supplier_id == supplier_id)

    column = SORT_COLUMNS.get(sort, Product.name)
    order = column.desc() if direction == "desc" else column.asc()
    stmt = stmt.order_by(order, Product.id)

    page = db.paginate(
        stmt,
        page=args.get("page", 1, type=int),
        per_page=current_app.config["ITEMS_PER_PAGE"],
        error_out=False,
    )
    return render_template(
        "products/list.html",
        page=page,
        categories=db.session.scalars(select(Category).order_by(Category.name)).all(),
        suppliers=db.session.scalars(select(Supplier).order_by(Supplier.name)).all(),
        filters={"q": q, "category": category_id, "supplier": supplier_id, "status": status},
        sort=sort,
        direction=direction,
    )


def _stock_history(product, days=60):
    """End-of-day quantity for each of the last `days` IST days."""
    first_day = ist_today() - timedelta(days=days - 1)
    rows = db.session.execute(
        select(StockMovement.qty_before, StockMovement.qty_after, StockMovement.created_at)
        .where(
            StockMovement.product_id == product.id,
            StockMovement.created_at >= ist_midnight_utc(first_day),
        )
        .order_by(StockMovement.created_at, StockMovement.id)
    ).all()

    level = rows[0].qty_before if rows else product.quantity
    closing = {to_ist(created_at).date(): after for _, after, created_at in rows}
    labels, values = [], []
    for offset in range(days):
        day = first_day + timedelta(days=offset)
        level = closing.get(day, level)
        labels.append(day.strftime("%d %b"))
        values.append(level)
    return {
        "labels": labels,
        "values": values,
        "reorder_level": product.reorder_level,
        "unit": product.unit,
    }


@bp.route("/<int:product_id>")
@login_required
def detail(product_id):
    product = _get_product(product_id)
    history = db.session.scalars(
        select(StockMovement)
        .options(joinedload(StockMovement.user), joinedload(StockMovement.supplier))
        .where(StockMovement.product_id == product.id)
        .order_by(StockMovement.created_at.desc(), StockMovement.id.desc())
        .limit(15)
    ).all()
    return render_template(
        "products/detail.html",
        product=product,
        history=history,
        chart=_stock_history(product),
    )


@bp.route("/new", methods=["GET", "POST"])
@role_required(Role.MANAGER)
def create():
    form = ProductForm()
    if form.validate_on_submit():
        product = Product(quantity=0)
        _apply_form(form, product)
        db.session.add(product)
        db.session.flush()
        record_audit("product.created", target=product.sku, details={"name": product.name})
        db.session.commit()
        flash(f"{product.sku} added. Record a stock-in to set its opening quantity.", "success")
        return redirect(url_for("products.detail", product_id=product.id))
    return render_template("products/form.html", form=form, product=None)


@bp.route("/<int:product_id>/edit", methods=["GET", "POST"])
@login_required
def edit(product_id):
    product = _get_product(product_id)
    form = ProductForm(obj=product, product=product)
    if not current_user.has_role(Role.MANAGER):
        form.restrict_to(STAFF_EDITABLE)

    if request.method == "GET" and form.supplier_id is not None:
        form.supplier_id.data = product.supplier_id or 0

    if form.validate_on_submit():
        before = _snapshot(product)
        _apply_form(form, product)
        changes = diff_dicts(before, _snapshot(product))
        if changes:
            record_audit("product.updated", target=product.sku, details=changes)
            db.session.commit()
            flash(f"Saved changes to {product.sku}.", "success")
        else:
            flash("Nothing changed.", "info")
        return redirect(url_for("products.detail", product_id=product.id))

    return render_template("products/form.html", form=form, product=product)


@bp.route("/<int:product_id>/archive", methods=["POST"])
@role_required(Role.MANAGER)
def toggle_archive(product_id):
    product = _get_product(product_id)
    product.is_active = not product.is_active
    action = "product.restored" if product.is_active else "product.archived"
    record_audit(action, target=product.sku, details={"name": product.name})
    db.session.commit()
    if product.is_active:
        flash(f"{product.sku} restored to the active catalogue.", "success")
    else:
        flash(f"{product.sku} archived. Its stock history is kept.", "success")
    return redirect(url_for("products.detail", product_id=product.id))
