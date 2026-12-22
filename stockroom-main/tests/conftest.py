from decimal import Decimal

import pytest
from sqlalchemy import select
from werkzeug.security import generate_password_hash

from app import create_app
from app.extensions import db
from app.models import Category, Product, Role, Supplier, User

PASSWORD = "Counter42x"
# Hashed once with a cheap setting; the default scrypt hash would make every
# fixture and login noticeably slow.
PASSWORD_HASH = generate_password_hash(PASSWORD, method="pbkdf2:sha256:1000")


def seed_basics():
    for username, role in (("admin", Role.ADMIN), ("manager", Role.MANAGER), ("staff", Role.STAFF)):
        user = User(
            username=username,
            full_name=f"{username.title()} User",
            role=role,
            password_hash=PASSWORD_HASH,
        )
        db.session.add(user)

    storage = Category(name="Storage")
    kaveri = Supplier(name="Kaveri Systems", city="Bengaluru")
    db.session.add(
        Product(
            sku="STO-PD-0102",
            name="SanDisk Cruzer Blade 64GB",
            category=storage,
            supplier=kaveri,
            cost_price=Decimal("380.00"),
            selling_price=Decimal("499.00"),
            reorder_level=5,
            quantity=10,
            location="R2-B01",
        )
    )
    db.session.commit()


@pytest.fixture
def app():
    # Requests run in their own app context (no context is held open
    # between them), so Flask-Login can't reuse a cached user from `g`.
    # The in-memory SQLite database survives because Flask-SQLAlchemy
    # uses a single shared connection for it.
    app = create_app("testing")
    with app.app_context():
        db.create_all()
        seed_basics()
    yield app
    with app.app_context():
        db.drop_all()


@pytest.fixture
def client(app):
    return app.test_client()


def login(client, username, password=PASSWORD, **extra):
    return client.post("/login", data={"username": username, "password": password, **extra})


@pytest.fixture
def as_admin(client):
    login(client, "admin")
    return client


@pytest.fixture
def as_manager(client):
    login(client, "manager")
    return client


@pytest.fixture
def as_staff(client):
    login(client, "staff")
    return client


@pytest.fixture
def ctx(app):
    """An app context for tests that talk to the database directly."""
    with app.app_context():
        yield


def get_user(username):
    return db.session.scalar(select(User).where(User.username == username))


def get_product(sku="STO-PD-0102"):
    return db.session.scalar(select(Product).where(Product.sku == sku))
