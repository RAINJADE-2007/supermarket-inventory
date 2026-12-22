import pytest

from app.auth.forms import password_problem
from app.extensions import db
from tests.conftest import PASSWORD, get_user, login


@pytest.fixture
def must_change(app):
    with app.app_context():
        get_user("staff").must_change_password = True
        db.session.commit()


def test_temporary_password_forces_a_change_first(client, must_change):
    response = login(client, "staff")
    assert response.headers["Location"] == "/account/password"

    for path in ("/", "/products/", "/stock/movements"):
        response = client.get(path)
        assert response.status_code == 302
        assert response.headers["Location"] == "/account/password"

    api = client.get("/api/alerts")
    assert api.status_code == 403
    assert api.get_json()["error"] == "Password change required."


def test_new_password_gives_full_access(client, app, must_change):
    login(client, "staff")
    response = client.post(
        "/account/password",
        data={"current_password": PASSWORD, "new_password": "Shelf2026x", "confirm": "Shelf2026x"},
    )
    assert response.status_code == 302
    assert client.get("/").status_code == 200

    with app.app_context():
        user = get_user("staff")
        assert not user.must_change_password
        assert user.check_password("Shelf2026x")


def test_wrong_current_password_is_rejected(as_staff, app):
    response = as_staff.post(
        "/account/password",
        data={"current_password": "nope", "new_password": "Shelf2026x", "confirm": "Shelf2026x"},
    )
    assert b"Current password is incorrect." in response.data
    with app.app_context():
        assert get_user("staff").check_password(PASSWORD)


@pytest.mark.parametrize(
    "candidate, problem",
    [
        ("Sh0rt", "Use at least 8 characters."),
        ("alllowercase1", "Mix uppercase and lowercase letters."),
        ("NoDigitsHere", "Include at least one number."),
        ("Staff2026xyz", "Don't include your username in the password."),
    ],
)
def test_password_strength_rules(candidate, problem):
    assert password_problem(candidate, "staff") == problem


def test_strong_password_passes():
    assert password_problem("Counter42x", "staff") is None


def test_new_password_must_differ_from_current(as_staff):
    response = as_staff.post(
        "/account/password",
        data={"current_password": PASSWORD, "new_password": PASSWORD, "confirm": PASSWORD},
    )
    assert b"different from the current one" in response.data
