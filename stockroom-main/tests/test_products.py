from decimal import Decimal

from sqlalchemy import select

from app.extensions import db
from app.models import AuditLog, Category, Product
from tests.conftest import get_product

VALID = {
    "sku": "acc-kb-0012",
    "name": "Logitech MK270 Wireless Combo",
    "category_id": 1,
    "supplier_id": 1,
    "unit": "pcs",
    "cost_price": "1450",
    "selling_price": "1795",
    "reorder_level": "10",
    "location": "r1-b01",
    "description": "",
}


def test_manager_can_create_a_product(as_manager, app):
    response = as_manager.post("/products/new", data=VALID)
    assert response.status_code == 302
    with app.app_context():
        product = get_product("ACC-KB-0012")
        assert product.name == "Logitech MK270 Wireless Combo"
        assert product.quantity == 0
        assert product.location == "R1-B01"
        assert product.cost_price == Decimal("1450.00")


def test_duplicate_sku_is_rejected(as_manager, app):
    response = as_manager.post("/products/new", data={**VALID, "sku": "STO-PD-0102"})
    assert response.status_code == 200
    assert b"is already used by" in response.data
    with app.app_context():
        assert len(db.session.scalars(select(Product)).all()) == 1


def test_sku_format_is_validated(as_manager):
    response = as_manager.post("/products/new", data={**VALID, "sku": "KEYBOARD-1"})
    assert b"Use the format ABC-DE-1234" in response.data


def test_selling_below_cost_is_rejected(as_manager):
    response = as_manager.post("/products/new", data={**VALID, "selling_price": "999"})
    assert b"can&#39;t be lower than the cost price" in response.data


def test_quantity_cannot_be_set_from_the_form(as_manager, app):
    as_manager.post("/products/1/edit", data={**VALID, "sku": "STO-PD-0102", "quantity": "999"})
    with app.app_context():
        assert get_product().quantity == 10


def test_product_edit_is_audited_with_old_and_new_values(as_manager, app):
    as_manager.post(
        "/products/1/edit",
        data={
            **VALID,
            "sku": "STO-PD-0102",
            "name": "SanDisk Cruzer Blade 64GB",
            "cost_price": "395",
            "selling_price": "529",
            "reorder_level": "5",
            "location": "R2-B01",
        },
    )
    with app.app_context():
        entry = db.session.scalar(select(AuditLog).where(AuditLog.action == "product.updated"))
        assert entry.target == "STO-PD-0102"
        assert entry.details["cost_price"] == ["380.00", "395.00"]
        assert entry.details["selling_price"] == ["499.00", "529.00"]
        assert "name" not in entry.details


def test_archived_products_leave_the_list_and_alerts(as_manager, app):
    as_manager.post("/stock/new", data={"kind": "out", "product_id": 1, "quantity": 8})
    assert b"SanDisk" in as_manager.get("/stock/alerts").data

    as_manager.post("/products/1/archive")
    assert b"SanDisk" not in as_manager.get("/products/").data
    assert b"SanDisk" not in as_manager.get("/stock/alerts").data
    assert b"SanDisk" in as_manager.get("/products/?status=archived").data


def test_category_in_use_cannot_be_deleted(as_manager, app):
    response = as_manager.post("/catalog/categories/1/delete", follow_redirects=True)
    assert b"still belong to it" in response.data
    with app.app_context():
        assert db.session.get(Category, 1) is not None


def test_unused_category_can_be_deleted(as_manager, app):
    as_manager.post("/catalog/categories/new", data={"name": "Gaming", "description": ""})
    with app.app_context():
        gaming = db.session.scalar(select(Category).where(Category.name == "Gaming"))
    as_manager.post(f"/catalog/categories/{gaming.id}/delete")
    with app.app_context():
        assert db.session.get(Category, gaming.id) is None


def test_supplier_with_stock_in_history_cannot_be_deleted(as_manager, app):
    with app.app_context():
        product = get_product()
        product.supplier = None
        db.session.commit()
    as_manager.post(
        "/stock/new",
        data={
            "kind": "in",
            "product_id": 1,
            "quantity": 5,
            "supplier_id": 1,
            "reference": "KSPL/1",
        },
    )
    response = as_manager.post("/catalog/suppliers/1/delete", follow_redirects=True)
    assert b"stock-in record reference it" in response.data
