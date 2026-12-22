import pytest

from app import create_app
from app.extensions import db
from tests.conftest import get_product, login, seed_basics


def test_dashboard_payload_shape(as_staff):
    response = as_staff.get("/api/dashboard")
    assert response.status_code == 200
    data = response.get_json()

    assert set(data) == {
        "generated_at",
        "kpis",
        "flow",
        "value_by_category",
        "top_movers",
        "recent",
        "alerts",
    }
    assert set(data["kpis"]) == {
        "total_skus",
        "stock_value",
        "low_stock",
        "out_of_stock",
        "movements_today",
    }
    assert data["kpis"]["total_skus"] == 1
    assert data["kpis"]["stock_value"] == 3800.0
    assert len(data["flow"]["labels"]) == len(data["flow"]["in"]) == len(data["flow"]["out"]) == 30
    assert data["value_by_category"]["labels"] == ["Storage"]


def test_dashboard_reflects_a_new_movement(as_staff):
    as_staff.post("/stock/new", data={"kind": "out", "product_id": 1, "quantity": 6})
    data = as_staff.get("/api/dashboard").get_json()

    assert data["kpis"]["movements_today"] == 1
    assert data["kpis"]["low_stock"] == 1
    assert data["flow"]["out"][-1] == 6
    assert data["recent"][0]["sku"] == "STO-PD-0102"
    assert data["recent"][0]["change"] == -6
    assert data["top_movers"]["values"] == [6]


def test_alerts_payload(as_staff):
    assert as_staff.get("/api/alerts").get_json() == {"count": 0, "items": []}
    as_staff.post("/stock/new", data={"kind": "out", "product_id": 1, "quantity": 10})
    alerts = as_staff.get("/api/alerts").get_json()
    assert alerts["count"] == 1
    item = alerts["items"][0]
    assert item["status"] == "out"
    assert item["url"] == "/products/1"
    assert {"id", "sku", "name", "quantity", "reorder_level", "unit"} <= set(item)


def test_api_returns_401_json_when_signed_out(client):
    response = client.get("/api/dashboard")
    assert response.status_code == 401
    assert response.get_json() == {"error": "Authentication required."}


def test_quick_movement_endpoint(as_staff, app):
    response = as_staff.post("/api/products/1/movements", json={"kind": "out", "quantity": 6})
    assert response.status_code == 201
    body = response.get_json()
    assert body["product"] == {"id": 1, "quantity": 4, "reorder_level": 5, "status": "low"}
    assert "reorder level" in body["warning"]

    response = as_staff.post("/api/products/1/movements", json={"kind": "out", "quantity": 50})
    assert response.status_code == 400
    assert "Only 4 pcs" in response.get_json()["error"]


def test_quick_adjustment_is_manager_only(as_staff):
    response = as_staff.post(
        "/api/products/1/movements", json={"kind": "adjust", "quantity": -1, "reason": "lost"}
    )
    assert response.status_code == 403


@pytest.fixture
def csrf_app():
    app = create_app("testing")
    app.config["WTF_CSRF_ENABLED"] = True
    with app.app_context():
        db.create_all()
        seed_basics()
    yield app
    with app.app_context():
        db.drop_all()


def test_csrf_is_enforced_on_forms_and_ajax(csrf_app):
    client = csrf_app.test_client()
    assert client.post("/login", data={"username": "staff", "password": "x"}).status_code == 400

    page = client.get("/login").get_data(as_text=True)
    token = page.split('name="csrf_token" type="hidden" value="')[1].split('"')[0]
    assert login(client, "staff", csrf_token=token).status_code == 302

    url = "/api/products/1/movements"
    assert client.post(url, json={"kind": "out", "quantity": 1}).status_code == 400
    response = client.post(url, json={"kind": "out", "quantity": 1}, headers={"X-CSRFToken": token})
    assert response.status_code == 201
    with csrf_app.app_context():
        assert get_product().quantity == 9
