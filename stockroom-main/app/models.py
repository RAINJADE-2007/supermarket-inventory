from datetime import UTC, datetime
from decimal import Decimal

from flask_login import UserMixin
from sqlalchemy import JSON, CheckConstraint, ForeignKey, Numeric, String, Text
from sqlalchemy.orm import Mapped, mapped_column, relationship
from werkzeug.security import check_password_hash, generate_password_hash

from .extensions import db


def utcnow():
    # Stored as naive UTC so the same values work on SQLite, Postgres and MySQL.
    return datetime.now(UTC).replace(tzinfo=None)


class Role:
    STAFF = "staff"
    MANAGER = "manager"
    ADMIN = "admin"

    CHOICES = [(STAFF, "Staff"), (MANAGER, "Manager"), (ADMIN, "Admin")]
    RANK = {STAFF: 1, MANAGER: 2, ADMIN: 3}


class MovementType:
    IN = "in"
    OUT = "out"
    ADJUST = "adjust"
    RETURN = "return"

    LABELS = {
        IN: "Stock in",
        OUT: "Stock out",
        ADJUST: "Adjustment",
        RETURN: "Return",
    }


class AdjustReason:
    DAMAGED = "damaged"
    LOST = "lost"
    COUNT = "count_correction"

    LABELS = {
        DAMAGED: "Damaged",
        LOST: "Lost / missing",
        COUNT: "Count correction",
    }
    DECREASE_ONLY = {DAMAGED, LOST}


class User(UserMixin, db.Model):
    __tablename__ = "users"

    id: Mapped[int] = mapped_column(primary_key=True)
    username: Mapped[str] = mapped_column(String(40), unique=True)
    full_name: Mapped[str] = mapped_column(String(80))
    email: Mapped[str | None] = mapped_column(String(120))
    password_hash: Mapped[str] = mapped_column(String(255))
    role: Mapped[str] = mapped_column(String(20), default=Role.STAFF)
    is_active: Mapped[bool] = mapped_column(default=True)
    must_change_password: Mapped[bool] = mapped_column(default=False)
    failed_logins: Mapped[int] = mapped_column(default=0)
    locked_until: Mapped[datetime | None]
    last_login_at: Mapped[datetime | None]
    created_at: Mapped[datetime] = mapped_column(default=utcnow)

    def set_password(self, password):
        self.password_hash = generate_password_hash(password)

    def check_password(self, password):
        return check_password_hash(self.password_hash, password)

    def has_role(self, role):
        """True when the user's role is `role` or ranks above it."""
        return Role.RANK.get(self.role, 0) >= Role.RANK[role]

    @property
    def is_admin(self):
        return self.role == Role.ADMIN

    @property
    def is_locked(self):
        return self.locked_until is not None and self.locked_until > utcnow()

    @property
    def initials(self):
        parts = self.full_name.split()
        return "".join(p[0] for p in parts[:2]).upper() or self.username[:2].upper()

    def __repr__(self):
        return f"<User {self.username} ({self.role})>"


class Category(db.Model):
    __tablename__ = "categories"

    id: Mapped[int] = mapped_column(primary_key=True)
    name: Mapped[str] = mapped_column(String(60), unique=True)
    description: Mapped[str] = mapped_column(String(255), default="")
    created_at: Mapped[datetime] = mapped_column(default=utcnow)

    products: Mapped[list["Product"]] = relationship(back_populates="category")

    def __repr__(self):
        return f"<Category {self.name}>"


class Supplier(db.Model):
    __tablename__ = "suppliers"

    id: Mapped[int] = mapped_column(primary_key=True)
    name: Mapped[str] = mapped_column(String(120), unique=True)
    contact_name: Mapped[str] = mapped_column(String(80), default="")
    phone: Mapped[str] = mapped_column(String(20), default="")
    email: Mapped[str] = mapped_column(String(120), default="")
    city: Mapped[str] = mapped_column(String(60), default="")
    gstin: Mapped[str] = mapped_column(String(15), default="")
    created_at: Mapped[datetime] = mapped_column(default=utcnow)

    products: Mapped[list["Product"]] = relationship(back_populates="supplier")

    def __repr__(self):
        return f"<Supplier {self.name}>"


class Product(db.Model):
    __tablename__ = "products"
    # Backstop for the stock service: even a buggy code path can't persist a
    # negative quantity.
    __table_args__ = (CheckConstraint("quantity >= 0", name="quantity_non_negative"),)

    id: Mapped[int] = mapped_column(primary_key=True)
    sku: Mapped[str] = mapped_column(String(20), unique=True)
    name: Mapped[str] = mapped_column(String(120), index=True)
    description: Mapped[str] = mapped_column(Text, default="")
    category_id: Mapped[int] = mapped_column(ForeignKey("categories.id"))
    supplier_id: Mapped[int | None] = mapped_column(ForeignKey("suppliers.id"))
    unit: Mapped[str] = mapped_column(String(16), default="pcs")
    cost_price: Mapped[Decimal] = mapped_column(Numeric(10, 2))
    selling_price: Mapped[Decimal] = mapped_column(Numeric(10, 2))
    quantity: Mapped[int] = mapped_column(default=0)
    reorder_level: Mapped[int] = mapped_column(default=10)
    location: Mapped[str] = mapped_column(String(30), default="")
    is_active: Mapped[bool] = mapped_column(default=True)
    created_at: Mapped[datetime] = mapped_column(default=utcnow)
    updated_at: Mapped[datetime] = mapped_column(default=utcnow, onupdate=utcnow)

    category: Mapped[Category] = relationship(back_populates="products")
    supplier: Mapped[Supplier | None] = relationship(back_populates="products")

    @classmethod
    def low_stock_clause(cls):
        return (cls.is_active.is_(True)) & (cls.quantity <= cls.reorder_level)

    @property
    def stock_status(self):
        if self.quantity == 0:
            return "out"
        if self.quantity <= self.reorder_level:
            return "low"
        return "in"

    @property
    def is_low_stock(self):
        return self.quantity <= self.reorder_level

    @property
    def stock_value(self):
        return self.quantity * (self.cost_price or Decimal("0"))

    @property
    def margin_percent(self):
        if not self.selling_price:
            return None
        return (self.selling_price - self.cost_price) / self.selling_price * 100

    def __repr__(self):
        return f"<Product {self.sku}>"


class StockMovement(db.Model):
    """One row per quantity change. Rows are never updated or deleted."""

    __tablename__ = "stock_movements"

    id: Mapped[int] = mapped_column(primary_key=True)
    product_id: Mapped[int] = mapped_column(ForeignKey("products.id"), index=True)
    kind: Mapped[str] = mapped_column(String(10), index=True)
    change: Mapped[int]
    qty_before: Mapped[int]
    qty_after: Mapped[int]
    reason: Mapped[str | None] = mapped_column(String(30))
    reference: Mapped[str | None] = mapped_column(String(60))
    supplier_id: Mapped[int | None] = mapped_column(ForeignKey("suppliers.id"))
    note: Mapped[str] = mapped_column(String(255), default="")
    user_id: Mapped[int] = mapped_column(ForeignKey("users.id"))
    created_at: Mapped[datetime] = mapped_column(default=utcnow, index=True)

    product: Mapped[Product] = relationship()
    supplier: Mapped[Supplier | None] = relationship()
    user: Mapped[User] = relationship()

    @property
    def kind_label(self):
        return MovementType.LABELS.get(self.kind, self.kind)

    @property
    def reason_label(self):
        return AdjustReason.LABELS.get(self.reason, self.reason or "")

    def __repr__(self):
        return f"<StockMovement {self.kind} {self.change:+d} product={self.product_id}>"


class AuditLog(db.Model):
    __tablename__ = "audit_log"

    id: Mapped[int] = mapped_column(primary_key=True)
    created_at: Mapped[datetime] = mapped_column(default=utcnow, index=True)
    user_id: Mapped[int | None] = mapped_column(ForeignKey("users.id"))
    # Kept separately from user_id so failed logins for unknown usernames
    # are still traceable.
    username: Mapped[str] = mapped_column(String(40), default="")
    action: Mapped[str] = mapped_column(String(40), index=True)
    target: Mapped[str] = mapped_column(String(120), default="")
    details: Mapped[dict | None] = mapped_column(JSON)
    ip_address: Mapped[str] = mapped_column(String(45), default="")

    user: Mapped[User | None] = relationship()

    def __repr__(self):
        return f"<AuditLog {self.action} {self.target}>"
