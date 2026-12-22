from datetime import timedelta

from sqlalchemy import Float, cast, func, select, update

from .extensions import db
from .models import AdjustReason, MovementType, Product, StockMovement, utcnow

DIRECTION = {MovementType.IN: 1, MovementType.RETURN: 1, MovementType.OUT: -1}


class StockError(Exception):
    """A movement that can't be applied. The message is safe to show users."""


def _signed_change(kind, quantity, reason):
    if not isinstance(quantity, int) or isinstance(quantity, bool):
        raise StockError("Quantity must be a whole number.")

    if kind == MovementType.ADJUST:
        if reason not in AdjustReason.LABELS:
            raise StockError("Pick a reason for the adjustment.")
        if quantity == 0:
            raise StockError("An adjustment has to change the quantity.")
        if reason in AdjustReason.DECREASE_ONLY and quantity > 0:
            raise StockError("Damaged or lost stock can only reduce the quantity.")
        return quantity

    if kind not in DIRECTION:
        raise StockError(f"Unknown movement type '{kind}'.")
    if quantity <= 0:
        raise StockError("Quantity must be at least 1.")
    return DIRECTION[kind] * quantity


def record_movement(
    product,
    kind,
    quantity,
    user,
    *,
    reason=None,
    reference=None,
    supplier=None,
    note="",
    commit=True,
):
    """Change a product's quantity and append the change to the ledger.

    `quantity` is a positive count for in/out/return. For adjustments it is
    the signed change, e.g. -2 for two damaged units. The new quantity and
    the movement row are saved together or not at all; on failure the
    session is rolled back.
    """
    change = _signed_change(kind, quantity, reason)
    if not product.is_active:
        raise StockError(f"{product.sku} is archived. Restore it before moving stock.")

    try:
        # A guarded UPDATE instead of read-modify-write: the database checks
        # and applies the change in one statement, so two simultaneous
        # stock-outs can't both pass a stale "enough stock?" check.
        result = db.session.execute(
            update(Product)
            .where(Product.id == product.id, Product.quantity + change >= 0)
            .values(quantity=Product.quantity + change)
            .execution_options(synchronize_session=False)
        )
        if result.rowcount != 1:
            db.session.rollback()
            available = db.session.scalar(select(Product.quantity).where(Product.id == product.id))
            raise StockError(
                f"Only {available} {product.unit} of {product.sku} in stock, "
                f"can't remove {abs(change)}."
            )

        db.session.refresh(product, ["quantity"])
        movement = StockMovement(
            product=product,
            kind=kind,
            change=change,
            qty_before=product.quantity - change,
            qty_after=product.quantity,
            reason=reason if kind == MovementType.ADJUST else None,
            reference=(reference or "").strip() or None,
            supplier=supplier,
            note=(note or "").strip(),
            user=user,
        )
        db.session.add(movement)
        db.session.flush()
    except StockError:
        raise
    except Exception:
        db.session.rollback()
        raise

    if commit:
        db.session.commit()
    return movement


def crossed_reorder_level(movement):
    """True when this movement took the product to or below its reorder level."""
    level = movement.product.reorder_level
    return movement.change < 0 and movement.qty_after <= level


def low_stock_query():
    """Active products at or below their reorder level, most urgent first."""
    fill_ratio = cast(Product.quantity, Float) / func.nullif(Product.reorder_level, 0)
    return (
        select(Product)
        .where(Product.low_stock_clause())
        .order_by(Product.quantity > 0, fill_ratio, Product.name)
    )


def low_stock_count():
    return db.session.scalar(select(func.count(Product.id)).where(Product.low_stock_clause()))


def units_out_by_product(days=30, product_ids=None):
    since = utcnow() - timedelta(days=days)
    stmt = (
        select(StockMovement.product_id, func.sum(-StockMovement.change))
        .where(StockMovement.kind == MovementType.OUT, StockMovement.created_at >= since)
        .group_by(StockMovement.product_id)
    )
    if product_ids is not None:
        stmt = stmt.where(StockMovement.product_id.in_(product_ids))
    return {pid: int(total) for pid, total in db.session.execute(stmt)}


def suggested_reorder_qty(product, recent_demand):
    """Enough to cover 30 days of recent demand or twice the reorder level."""
    target = max(product.reorder_level * 2, recent_demand)
    return max(target - product.quantity, 1)
