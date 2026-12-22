from flask import abort, flash, redirect, render_template, url_for
from flask_login import login_required
from sqlalchemy import func, select

from ..audit import record_audit
from ..decorators import role_required
from ..extensions import db
from ..models import Category, Product, Role, StockMovement, Supplier
from . import bp
from .forms import CategoryForm, SupplierForm


def _get_or_404(model, object_id):
    obj = db.session.get(model, object_id)
    if obj is None:
        abort(404)
    return obj


def _product_counts(column):
    rows = db.session.execute(select(column, func.count(Product.id)).group_by(column))
    return dict(rows.all())


@bp.route("/categories")
@login_required
def categories():
    items = db.session.scalars(select(Category).order_by(Category.name)).all()
    return render_template(
        "catalog/categories.html",
        categories=items,
        counts=_product_counts(Product.category_id),
    )


@bp.route("/categories/new", methods=["GET", "POST"])
@bp.route("/categories/<int:category_id>/edit", methods=["GET", "POST"])
@role_required(Role.MANAGER)
def edit_category(category_id=None):
    category = _get_or_404(Category, category_id) if category_id else None
    form = CategoryForm(obj=category, category=category)
    if form.validate_on_submit():
        is_new = category is None
        if is_new:
            category = Category()
            db.session.add(category)
        form.populate_obj(category)
        db.session.flush()
        record_audit("category.created" if is_new else "category.updated", target=category.name)
        db.session.commit()
        flash(f"Category '{category.name}' saved.", "success")
        return redirect(url_for("catalog.categories"))
    return render_template("catalog/category_form.html", form=form, category=category)


@bp.route("/categories/<int:category_id>/delete", methods=["POST"])
@role_required(Role.MANAGER)
def delete_category(category_id):
    category = _get_or_404(Category, category_id)
    in_use = db.session.scalar(
        select(func.count(Product.id)).where(Product.category_id == category.id)
    )
    if in_use:
        flash(
            f"Can't delete '{category.name}': {in_use} product{'s' if in_use != 1 else ''} "
            "still belong to it (archived ones included). Move them to another category first.",
            "danger",
        )
        return redirect(url_for("catalog.categories"))
    record_audit("category.deleted", target=category.name)
    db.session.delete(category)
    db.session.commit()
    flash(f"Category '{category.name}' deleted.", "success")
    return redirect(url_for("catalog.categories"))


@bp.route("/suppliers")
@login_required
def suppliers():
    items = db.session.scalars(select(Supplier).order_by(Supplier.name)).all()
    return render_template(
        "catalog/suppliers.html",
        suppliers=items,
        counts=_product_counts(Product.supplier_id),
    )


@bp.route("/suppliers/new", methods=["GET", "POST"])
@bp.route("/suppliers/<int:supplier_id>/edit", methods=["GET", "POST"])
@role_required(Role.MANAGER)
def edit_supplier(supplier_id=None):
    supplier = _get_or_404(Supplier, supplier_id) if supplier_id else None
    form = SupplierForm(obj=supplier, supplier=supplier)
    if form.validate_on_submit():
        is_new = supplier is None
        if is_new:
            supplier = Supplier()
            db.session.add(supplier)
        form.populate_obj(supplier)
        db.session.flush()
        record_audit("supplier.created" if is_new else "supplier.updated", target=supplier.name)
        db.session.commit()
        flash(f"Supplier '{supplier.name}' saved.", "success")
        return redirect(url_for("catalog.suppliers"))
    return render_template("catalog/supplier_form.html", form=form, supplier=supplier)


@bp.route("/suppliers/<int:supplier_id>/delete", methods=["POST"])
@role_required(Role.MANAGER)
def delete_supplier(supplier_id):
    supplier = _get_or_404(Supplier, supplier_id)
    products = db.session.scalar(
        select(func.count(Product.id)).where(Product.supplier_id == supplier.id)
    )
    receipts = db.session.scalar(
        select(func.count(StockMovement.id)).where(StockMovement.supplier_id == supplier.id)
    )
    if products or receipts:
        reasons = []
        if products:
            reasons.append(f"{products} product{'s' if products != 1 else ''} list it as supplier")
        if receipts:
            reasons.append(f"{receipts} stock-in record{'s' if receipts != 1 else ''} reference it")
        flash(f"Can't delete '{supplier.name}': {' and '.join(reasons)}.", "danger")
        return redirect(url_for("catalog.suppliers"))
    record_audit("supplier.deleted", target=supplier.name)
    db.session.delete(supplier)
    db.session.commit()
    flash(f"Supplier '{supplier.name}' deleted.", "success")
    return redirect(url_for("catalog.suppliers"))
