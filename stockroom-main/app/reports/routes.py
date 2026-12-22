from decimal import Decimal

from flask import render_template
from sqlalchemy import func, select
from sqlalchemy.orm import joinedload

from ..decorators import role_required
from ..extensions import db
from ..models import Category, Product, Role, utcnow
from ..utils import csv_response
from . import bp

STATUS_LABELS = {"in": "In stock", "low": "Low stock", "out": "Out of stock"}


def _valuation_rows():
    cost = func.coalesce(func.sum(Product.quantity * Product.cost_price), 0)
    retail = func.coalesce(func.sum(Product.quantity * Product.selling_price), 0)
    stmt = (
        select(
            Category.name,
            func.count(Product.id),
            func.coalesce(func.sum(Product.quantity), 0),
            cost,
            retail,
        )
        .outerjoin(Product, (Product.category_id == Category.id) & Product.is_active.is_(True))
        .group_by(Category.id, Category.name)
        .order_by(cost.desc(), Category.name)
    )
    rows = []
    for name, skus, units, cost_value, retail_value in db.session.execute(stmt):
        cost_value, retail_value = Decimal(cost_value), Decimal(retail_value)
        margin = retail_value - cost_value
        rows.append(
            {
                "category": name,
                "skus": skus,
                "units": int(units),
                "cost": cost_value,
                "retail": retail_value,
                "margin": margin,
                "margin_pct": (margin / retail_value * 100) if retail_value else None,
            }
        )
    return rows


@bp.route("/")
@role_required(Role.MANAGER)
def index():
    rows = _valuation_rows()
    totals = {
        "skus": sum(r["skus"] for r in rows),
        "units": sum(r["units"] for r in rows),
        "cost": sum((r["cost"] for r in rows), Decimal(0)),
        "retail": sum((r["retail"] for r in rows), Decimal(0)),
    }
    totals["margin"] = totals["retail"] - totals["cost"]
    totals["margin_pct"] = totals["margin"] / totals["retail"] * 100 if totals["retail"] else None

    products = db.session.scalars(select(Product).where(Product.is_active.is_(True))).all()
    status_counts = {key: 0 for key in STATUS_LABELS}
    for product in products:
        status_counts[product.stock_status] += 1

    return render_template(
        "reports/index.html",
        rows=rows,
        totals=totals,
        status_counts=status_counts,
        status_labels=STATUS_LABELS,
        generated_at=utcnow(),
    )


@bp.route("/products.csv")
@role_required(Role.MANAGER)
def export_products():
    products = db.session.scalars(
        select(Product)
        .options(joinedload(Product.category), joinedload(Product.supplier))
        .order_by(Product.sku)
    ).all()
    header = [
        "SKU",
        "Name",
        "Category",
        "Supplier",
        "Unit",
        "Quantity",
        "Reorder level",
        "Status",
        "Cost price",
        "Selling price",
        "Stock value (cost)",
        "Location",
        "Active",
    ]
    rows = (
        (
            p.sku,
            p.name,
            p.category.name,
            p.supplier.name if p.supplier else "",
            p.unit,
            p.quantity,
            p.reorder_level,
            STATUS_LABELS[p.stock_status],
            f"{p.cost_price:.2f}",
            f"{p.selling_price:.2f}",
            f"{p.stock_value:.2f}",
            p.location,
            "yes" if p.is_active else "no",
        )
        for p in products
    )
    return csv_response("products.csv", header, rows)
