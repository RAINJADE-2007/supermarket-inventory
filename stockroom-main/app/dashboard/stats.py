"""Queries behind the dashboard, shared by the page and the JSON API."""

from collections import defaultdict
from datetime import timedelta

from flask import url_for
from sqlalchemy import case, func, select
from sqlalchemy.orm import joinedload

from ..extensions import db
from ..filters import time_ago
from ..inventory import low_stock_count, low_stock_query
from ..models import Category, MovementType, Product, StockMovement, utcnow
from ..utils import ist_midnight_utc, ist_today, to_ist


def kpis():
    active = Product.is_active.is_(True)
    total_skus, stock_value, out_of_stock = db.session.execute(
        select(
            func.count(Product.id),
            func.coalesce(func.sum(Product.quantity * Product.cost_price), 0),
            func.coalesce(func.sum(case((Product.quantity == 0, 1), else_=0)), 0),
        ).where(active)
    ).one()
    today_start = ist_midnight_utc(ist_today())
    movements_today = db.session.scalar(
        select(func.count(StockMovement.id)).where(StockMovement.created_at >= today_start)
    )
    return {
        "total_skus": total_skus,
        "stock_value": float(stock_value),
        "low_stock": low_stock_count() - out_of_stock,
        "out_of_stock": out_of_stock,
        "movements_today": movements_today,
    }


def stock_flow(days=30):
    """Units received (stock in + returns) and issued per IST day."""
    first_day = ist_today() - timedelta(days=days - 1)
    rows = db.session.execute(
        select(StockMovement.kind, StockMovement.change, StockMovement.created_at).where(
            StockMovement.created_at >= ist_midnight_utc(first_day),
            StockMovement.kind.in_([MovementType.IN, MovementType.RETURN, MovementType.OUT]),
        )
    )
    # Bucketing in Python keeps the day boundaries in IST and avoids
    # database-specific date functions.
    received, issued = defaultdict(int), defaultdict(int)
    for kind, change, created_at in rows:
        day = to_ist(created_at).date()
        if kind == MovementType.OUT:
            issued[day] -= change
        else:
            received[day] += change

    dates = [first_day + timedelta(days=i) for i in range(days)]
    return {
        "labels": [d.strftime("%d %b") for d in dates],
        "in": [received[d] for d in dates],
        "out": [issued[d] for d in dates],
    }


def value_by_category():
    value = func.coalesce(func.sum(Product.quantity * Product.cost_price), 0)
    rows = db.session.execute(
        select(Category.name, value)
        .join(Product, Product.category_id == Category.id)
        .where(Product.is_active.is_(True))
        .group_by(Category.id, Category.name)
        .order_by(value.desc())
    ).all()
    return {
        "labels": [name for name, _ in rows],
        "values": [round(float(total), 2) for _, total in rows],
    }


def top_movers(days=30, limit=5):
    units = func.sum(-StockMovement.change).label("units")
    rows = db.session.execute(
        select(Product.id, Product.sku, Product.name, units)
        .join(StockMovement, StockMovement.product_id == Product.id)
        .where(
            StockMovement.kind == MovementType.OUT,
            StockMovement.created_at >= utcnow() - timedelta(days=days),
        )
        .group_by(Product.id, Product.sku, Product.name)
        .order_by(units.desc(), Product.name)
        .limit(limit)
    ).all()
    return {
        "labels": [name for _, _, name, _ in rows],
        "skus": [sku for _, sku, _, _ in rows],
        "values": [int(total) for *_, total in rows],
    }


def recent_movements(limit=8):
    return db.session.scalars(
        select(StockMovement)
        .options(joinedload(StockMovement.product), joinedload(StockMovement.user))
        .order_by(StockMovement.created_at.desc(), StockMovement.id.desc())
        .limit(limit)
    ).all()


def movement_json(movement):
    return {
        "id": movement.id,
        "kind": movement.kind,
        "kind_label": movement.kind_label,
        "change": movement.change,
        "qty_after": movement.qty_after,
        "sku": movement.product.sku,
        "product": movement.product.name,
        "product_url": url_for("products.detail", product_id=movement.product_id),
        "user": movement.user.full_name,
        "at": movement.created_at.isoformat() + "Z",
        "ago": time_ago(movement.created_at),
    }


def alert_json(product):
    return {
        "id": product.id,
        "sku": product.sku,
        "name": product.name,
        "quantity": product.quantity,
        "reorder_level": product.reorder_level,
        "unit": product.unit,
        "status": product.stock_status,
        "url": url_for("products.detail", product_id=product.id),
    }


def alerts_payload(limit=6):
    items = db.session.scalars(low_stock_query().limit(limit)).all()
    return {"count": low_stock_count(), "items": [alert_json(p) for p in items]}


def dashboard_payload():
    return {
        "generated_at": utcnow().isoformat() + "Z",
        "kpis": kpis(),
        "flow": stock_flow(),
        "value_by_category": value_by_category(),
        "top_movers": top_movers(),
        "recent": [movement_json(m) for m in recent_movements()],
        "alerts": alerts_payload(),
    }
