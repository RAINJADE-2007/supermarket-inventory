from datetime import timedelta

import pytest
from sqlalchemy import select

from app.extensions import db
from app.models import AuditLog, utcnow
from tests.conftest import PASSWORD, get_user, login


def test_login_success_redirects_to_dashboard(client):
    response = login(client, "staff")
    assert response.status_code == 302
    assert response.headers["Location"] == "/"
    assert client.get("/").status_code == 200


def test_username_is_case_insensitive(client):
    assert login(client, "  Staff ").status_code == 302


def test_wrong_password_is_rejected(client):
    response = login(client, "staff", "not-it")
    assert response.status_code == 401
    assert b"Invalid username or password." in response.data


def test_unknown_username_gets_the_same_message_and_is_audited(client, app):
    response = login(client, "ghost", "whatever1A")
    assert b"Invalid username or password." in response.data
    with app.app_context():
        entry = db.session.scalar(select(AuditLog).where(AuditLog.action == "login.failed"))
        assert entry.username == "ghost"
        assert entry.details["reason"] == "unknown username"


def test_account_locks_after_five_failures(client, app):
    for _ in range(4):
        login(client, "staff", "wrong-password")
    response = login(client, "staff", "wrong-password")
    assert b"locked for 15 minutes" in response.data

    # Even the right password is refused while the lock is active.
    response = login(client, "staff", PASSWORD)
    assert response.status_code == 401
    assert b"account is locked" in response.data

    with app.app_context():
        assert get_user("staff").is_locked
        actions = db.session.scalars(select(AuditLog.action)).all()
        assert actions.count("login.failed") == 5
        assert "account.locked" in actions
        assert "login.blocked" in actions


def test_lock_expires_after_the_lockout_window(client, app):
    with app.app_context():
        user = get_user("staff")
        user.locked_until = utcnow() - timedelta(seconds=1)
        db.session.commit()
    assert login(client, "staff").status_code == 302


def test_successful_login_resets_failed_attempts(client, app):
    login(client, "staff", "wrong-password")
    login(client, "staff", "wrong-password")
    login(client, "staff")
    with app.app_context():
        user = get_user("staff")
        assert user.failed_logins == 0
        assert user.last_login_at is not None


def test_deactivated_user_cannot_sign_in(client, app):
    with app.app_context():
        get_user("staff").is_active = False
        db.session.commit()
    response = login(client, "staff")
    assert response.status_code == 401
    assert b"deactivated" in response.data


def test_deactivating_a_user_ends_their_session(app):
    staff, admin = app.test_client(), app.test_client()
    login(staff, "staff")
    login(admin, "admin")
    staff_id = None
    with app.app_context():
        staff_id = get_user("staff").id
    admin.post(f"/admin/users/{staff_id}/toggle-active")

    response = staff.get("/products/")
    assert response.status_code == 302
    assert "/login" in response.headers["Location"]


def test_logout_needs_post(as_staff):
    assert as_staff.get("/logout").status_code == 405
    assert as_staff.post("/logout").status_code == 302
    assert as_staff.get("/").status_code == 302


@pytest.mark.parametrize(
    "next_url, expected",
    [
        ("/products/?status=low", "/products/?status=low"),
        ("https://evil.example.com/", "/"),
        ("//evil.example.com", "/"),
        ("/\\evil.example.com", "/"),
        ("javascript:alert(1)", "/"),
    ],
)
def test_next_parameter_only_allows_local_paths(client, next_url, expected):
    response = client.post(
        "/login",
        query_string={"next": next_url},
        data={"username": "staff", "password": PASSWORD},
    )
    assert response.headers["Location"] == expected
