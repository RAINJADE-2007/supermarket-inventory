from decimal import Decimal

import pytest

from tests.conftest import get_product

STAFF_FORBIDDEN = [
    (
        "post",
        "/stock/new",
        {"kind": "adjust", "product_id": 1, "quantity": -1, "reason": "damaged"},
    ),
    ("post", "/products/1/archive", None),
    ("get", "/products/new", None),
    ("post", "/catalog/categories/1/delete", None),
    ("get", "/stock/movements.csv", None),
    ("get", "/reports/", None),
    ("get", "/reports/products.csv", None),
    ("get", "/admin/users", None),
    ("post", "/admin/users/1/toggle-active", None),
    ("get", "/admin/audit", None),
]

MANAGER_FORBIDDEN = [
    ("get", "/admin/users", None),
    ("get", "/admin/users/new", None),
    ("post", "/admin/users/1/reset-password", {"password": "Temp2026xx"}),
    ("get", "/admin/audit", None),
]


@pytest.mark.parametrize("method, path, data", STAFF_FORBIDDEN)
def test_staff_gets_403(as_staff, method, path, data):
    response = getattr(as_staff, method)(path, data=data)
    assert response.status_code == 403


@pytest.mark.parametrize("method, path, data", MANAGER_FORBIDDEN)
def test_manager_gets_403_on_admin_pages(as_manager, method, path, data):
    response = getattr(as_manager, method)(path, data=data)
    assert response.status_code == 403


def test_anonymous_users_are_sent_to_login(client):
    response = client.get("/stock/movements?type=out")
    assert response.status_code == 302
    assert response.headers["Location"].startswith("/login?next=")


def test_staff_can_record_stock_out(as_staff, app):
    response = as_staff.post("/stock/new", data={"kind": "out", "product_id": 1, "quantity": 2})
    assert response.status_code == 302
    with app.app_context():
        assert get_product().quantity == 8


def test_staff_edit_ignores_price_fields(as_staff, app):
    as_staff.post(
        "/products/1/edit",
        data={
            "location": "r9-b99",
            "description": "Moved near the counter",
            "cost_price": "1.00",
            "selling_price": "2.00",
            "sku": "XXX-YY-0000",
        },
    )
    with app.app_context():
        product = get_product()
        assert product.location == "R9-B99"
        assert product.cost_price == Decimal("380.00")
        assert product.selling_price == Decimal("499.00")


def test_staff_does_not_see_manager_controls(as_staff):
    products = as_staff.get("/products/").get_data(as_text=True)
    assert "Add product" not in products
    assert "Export CSV" not in products

    detail = as_staff.get("/products/1").get_data(as_text=True)
    assert "Archive product" not in detail
    assert "Adjust stock" not in detail
    assert 'value="adjust"' not in detail

    nav = as_staff.get("/").get_data(as_text=True)
    assert "/admin/users" not in nav
    assert "/reports/" not in nav


def test_manager_sees_reports_but_not_admin(as_manager):
    page = as_manager.get("/").get_data(as_text=True)
    assert "/reports/" in page
    assert "/admin/audit" not in page


def test_manager_can_export_movements(as_manager):
    as_manager.post("/stock/new", data={"kind": "out", "product_id": 1, "quantity": 1})
    response = as_manager.get("/stock/movements.csv")
    assert response.status_code == 200
    assert response.mimetype == "text/csv"
    lines = response.get_data(as_text=True).lstrip("﻿").splitlines()
    assert lines[0].startswith("Time (IST),SKU,Product,Type,Change")
    assert "STO-PD-0102" in lines[1]
