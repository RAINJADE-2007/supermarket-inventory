from flask import abort, jsonify, request
from flask_login import current_user, login_required

from ..dashboard.stats import alerts_payload, dashboard_payload, movement_json
from ..extensions import db
from ..inventory import StockError, crossed_reorder_level, record_movement
from ..models import MovementType, Product, Role, Supplier
from . import bp


@bp.route("/dashboard")
@login_required
def dashboard():
    return jsonify(dashboard_payload())


@bp.route("/alerts")
@login_required
def alerts():
    return jsonify(alerts_payload())


@bp.route("/products/<int:product_id>/movements", methods=["POST"])
@login_required
def create_movement(product_id):
    """Quick stock movement from the product page.

    Expects JSON like {"kind": "out", "quantity": 2, "note": "..."} and the
    CSRF token in the X-CSRFToken header (checked by Flask-WTF).
    """
    product = db.session.get(Product, product_id)
    if product is None:
        abort(404)

    data = request.get_json(silent=True) or {}
    kind = data.get("kind")
    if kind == MovementType.ADJUST and not current_user.has_role(Role.MANAGER):
        return jsonify(error="Only managers and admins can adjust stock."), 403

    reference = str(data.get("reference") or "").strip()[:60]
    supplier = None
    if kind == MovementType.IN:
        if not reference:
            return jsonify(error="Enter the supplier invoice or challan number."), 400
        supplier_id = data.get("supplier_id") or product.supplier_id
        supplier = db.session.get(Supplier, supplier_id) if supplier_id else None
        if supplier is None:
            return jsonify(error="Pick the supplier this stock came from."), 400

    try:
        movement = record_movement(
            product,
            kind,
            data.get("quantity"),
            current_user,
            reason=data.get("reason") or None,
            reference=reference or None,
            supplier=supplier,
            note=str(data.get("note") or "")[:255],
        )
    except StockError as exc:
        return jsonify(error=str(exc)), 400

    warning = None
    if crossed_reorder_level(movement):
        warning = (
            f"{product.name} is out of stock."
            if product.quantity == 0
            else f"{product.name} is at or below its reorder level ({product.reorder_level})."
        )
    return (
        jsonify(
            movement=movement_json(movement),
            product={
                "id": product.id,
                "quantity": product.quantity,
                "reorder_level": product.reorder_level,
                "status": product.stock_status,
            },
            warning=warning,
        ),
        201,
    )
