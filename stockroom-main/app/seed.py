"""Builds the demo database: users, catalogue and ~60 days of stock history.

History is replayed day by day through record_movement(), so every row in
the ledger has a consistent qty_before/qty_after chain, exactly as if the
store had been using the app for two months.
"""

import random
from datetime import UTC, datetime, time, timedelta

from sqlalchemy import delete

from . import seed_data as data
from .extensions import db
from .inventory import record_movement
from .models import (
    AdjustReason,
    AuditLog,
    Category,
    MovementType,
    Product,
    StockMovement,
    Supplier,
    User,
    utcnow,
)
from .utils import IST, ist_today

HISTORY_DAYS = 60
HOLD_BACK_DAYS = 20  # short demo products stop being reordered this close to today
DRAIN_DAYS = 12


def clear_all():
    for model in (StockMovement, AuditLog, Product, Supplier, Category, User):
        db.session.execute(delete(model))
    db.session.commit()


def _at(day, hour, minute):
    """IST wall-clock time on `day`, converted to the naive UTC we store."""
    local = datetime.combine(day, time(hour, minute), tzinfo=IST)
    return local.astimezone(UTC).replace(tzinfo=None)


def _create_catalogue():
    go_live = _at(ist_today() - timedelta(days=HISTORY_DAYS - 1), 9, 0)
    users = {}
    for username, full_name, email, role in data.USERS:
        user = User(
            username=username, full_name=full_name, email=email, role=role, created_at=go_live
        )
        user.set_password(data.DEMO_PASSWORD)
        db.session.add(user)
        users[username] = user

    categories = []
    for name, description in data.CATEGORIES:
        category = Category(name=name, description=description, created_at=go_live)
        db.session.add(category)
        categories.append(category)

    suppliers, prefixes = {}, {}
    for key, (name, contact, phone, email, city, gstin, prefix) in data.SUPPLIERS.items():
        supplier = Supplier(
            name=name,
            contact_name=contact,
            phone=phone,
            email=email,
            city=city,
            gstin=gstin,
            created_at=go_live,
        )
        db.session.add(supplier)
        suppliers[key] = supplier
        prefixes[key] = prefix

    products = []
    for row in data.PRODUCTS:
        sku, name, cat, sup, unit, cost, price, reorder, location, weight, description = row
        product = Product(
            sku=sku,
            name=name,
            category=categories[cat],
            supplier=suppliers[sup],
            unit=unit,
            cost_price=cost,
            selling_price=price,
            reorder_level=reorder,
            location=location,
            description=description,
            quantity=0,
            created_at=go_live,
        )
        db.session.add(product)
        products.append((product, weight, prefixes[sup]))

    db.session.flush()
    return users, products


class _History:
    def __init__(self, users, products, rng):
        self.users = users
        self.products = [p for p, _, _ in products]
        self.weights = {p.id: weight for p, weight, _ in products}
        self.prefixes = {p.id: prefix for p, _, prefix in products}
        self.rng = rng
        self.invoice_no = 4100
        self.pending = {}  # product id -> IST day its restock arrives
        self.recent_sales = []
        self.short = set(data.END_OUT_OF_STOCK) | set(data.END_LOW_STOCK)
        self.now = utcnow()
        self.today = ist_today()
        # Indian financial year (April to March), as printed on GST invoices.
        start = self.today.year if self.today.month >= 4 else self.today.year - 1
        self.financial_year = f"{start % 100:02d}-{(start + 1) % 100:02d}"
        self.count = 0

    def move(self, product, kind, qty, user, when, **extra):
        movement = record_movement(product, kind, qty, user, commit=False, **extra)
        movement.created_at = when
        self.count += 1
        return movement

    def when(self, day, early=False):
        """A random time during store hours, never in the future."""
        if day == self.today:
            end = self.now - timedelta(minutes=2)
            start = min(_at(day, 9, 30), end - timedelta(hours=2))
        else:
            start, end = _at(day, 10, 0), _at(day, 20, 30)
        span = (end - start).total_seconds()
        if early:
            span = min(span, 2 * 3600)
        return start + timedelta(seconds=self.rng.uniform(0, span))

    def receive(self, product, qty, when):
        self.invoice_no += self.rng.randint(1, 9)
        user = self.users[self.rng.choice(["rahul", "sneha", "imran"])]
        reference = f"{self.prefixes[product.id]}/{self.financial_year}/{self.invoice_no}"
        self.move(
            product,
            MovementType.IN,
            qty,
            user,
            when,
            supplier=product.supplier,
            reference=reference,
        )

    def restock_qty(self, product):
        return round(product.reorder_level * self.rng.uniform(1.6, 2.4)) + self.rng.randint(0, 3)

    def sale_qty(self, product):
        return max(1, round(product.reorder_level * self.rng.uniform(0.15, 0.6)))

    def floor(self, product, days_left):
        """Lowest quantity random activity may leave a product at.

        Products meant to end the demo as "low" stop being reordered near
        the end; the floor keeps them from drifting all the way to zero.
        """
        if product.sku in data.END_LOW_STOCK and days_left <= HOLD_BACK_DAYS:
            return max(1, product.reorder_level // 2)
        return 0

    def pick_staff(self):
        return self.users[self.rng.choices(["sneha", "imran", "rahul"], [45, 40, 15])[0]]

    def sell(self, product, qty, when, floor=0):
        qty = min(qty, product.quantity - floor)
        if qty <= 0:
            return
        note = self.rng.choice(data.SALE_NOTES)
        self.move(product, MovementType.OUT, qty, self.pick_staff(), when, note=note)
        self.recent_sales.append(product)

    def random_sale(self, when, days_left):
        candidates = [p for p in self.products if p.quantity > self.floor(p, days_left)]
        if candidates:
            weights = [self.weights[p.id] for p in candidates]
            product = self.rng.choices(candidates, weights)[0]
            self.sell(product, self.sale_qty(product), when, self.floor(product, days_left))

    def settled(self, product, days_left):
        return product.sku in self.short and days_left <= HOLD_BACK_DAYS

    def random_return(self, when, days_left):
        sold = [p for p in self.recent_sales[-40:] if not self.settled(p, days_left)]
        if sold:
            product = self.rng.choice(sold)
            self.move(
                product,
                MovementType.RETURN,
                1,
                self.pick_staff(),
                when,
                note=self.rng.choice(data.RETURN_NOTES),
            )

    def random_adjustment(self, when, days_left):
        candidates = [
            p for p in self.products if p.quantity >= 3 and not self.settled(p, days_left)
        ]
        if not candidates:
            return
        product = self.rng.choice(candidates)
        user = self.users[self.rng.choices(["rahul", "kavya"], [80, 20])[0]]
        roll = self.rng.random()
        if roll < 0.5:
            reason, change, note = AdjustReason.DAMAGED, -1, self.rng.choice(data.DAMAGE_NOTES)
        elif roll < 0.65:
            reason, change, note = AdjustReason.LOST, -1, "Not found on shelf during count"
        else:
            reason, change = AdjustReason.COUNT, self.rng.choice([-2, -1, 1, 1])
            note = self.rng.choice(data.COUNT_NOTES)
        self.move(product, MovementType.ADJUST, change, user, when, reason=reason, note=note)

    def drain(self, product, days_left, when):
        """Sell a short product down towards its end-of-demo target."""
        target = 0 if product.sku in data.END_OUT_OF_STOCK else self.floor(product, days_left)
        excess = product.quantity - target
        if excess > 0:
            # Finish a day early so today's numbers look like a normal day.
            self.sell(product, -(-excess // (days_left - 1)), when, floor=target)

    def run(self):
        first_day = self.today - timedelta(days=HISTORY_DAYS - 1)
        opening = _at(first_day, 9, 15)
        for i, product in enumerate(self.products):
            qty = int(product.reorder_level * self.rng.uniform(1.5, 2.5)) + 1
            self.move(
                product,
                MovementType.IN,
                qty,
                self.users["kavya"],
                opening + timedelta(minutes=i),
                supplier=product.supplier,
                reference="OPENING",
                note="Opening stock entered at go-live",
            )

        for offset in range(1, HISTORY_DAYS):
            day = first_day + timedelta(days=offset)
            days_left = HISTORY_DAYS - offset

            events = []
            for product in self.products:
                due = self.pending.get(product.id)
                if due is not None and due <= day:
                    del self.pending[product.id]
                    events.append((self.when(day, early=True), "in", product))
            if 1 < days_left <= DRAIN_DAYS:
                events += [
                    (self.when(day), "drain", p)
                    for p in self.products
                    if p.sku in self.short and (days_left == 2 or self.rng.random() < 0.45)
                ]
            events += [(self.when(day), "sale", None) for _ in range(self.rng.randint(3, 6))]
            if self.rng.random() < 0.25:
                events.append((self.when(day), "return", None))
            if self.rng.random() < 0.12:
                events.append((self.when(day), "adjust", None))

            events.sort(key=lambda e: e[0])
            for when, action, product in events:
                if action == "in":
                    self.receive(product, self.restock_qty(product), when)
                elif action == "drain":
                    self.drain(product, days_left, when)
                elif action == "sale":
                    self.random_sale(when, days_left)
                elif action == "return":
                    self.random_return(when, days_left)
                else:
                    self.random_adjustment(when, days_left)

            for product in self.products:
                if product.quantity > product.reorder_level or product.id in self.pending:
                    continue
                if product.sku in self.short and days_left <= HOLD_BACK_DAYS + 3:
                    continue
                arrival = day + timedelta(days=self.rng.randint(1, 3))
                self.pending[product.id] = min(arrival, self.today)


def _seed_audit_log(users, rng):
    """A believable slice of audit history to go with the stock history."""
    today = ist_today()
    first_day = today - timedelta(days=HISTORY_DAYS - 1)
    ips = {
        "kavya": "192.168.1.10",
        "rahul": "192.168.1.14",
        "sneha": "192.168.1.21",
        "imran": "192.168.1.22",
    }
    entries = []

    def add(day, hour, minute, action, user=None, target="", details=None, username=None, ip=None):
        entries.append(
            AuditLog(
                created_at=_at(day, hour, minute),
                action=action,
                target=target,
                details=details,
                user_id=user.id if user else None,
                username=username or (user.username if user else ""),
                ip_address=ip or (ips[user.username] if user else ""),
            )
        )

    admin = users["kavya"]
    add(first_day, 9, 2, "login.success", admin, "kavya")
    for minute, name in enumerate(["rahul", "sneha", "imran"], start=5):
        add(first_day, 9, minute, "user.created", admin, name, {"role": users[name].role})

    for offset in range(1, HISTORY_DAYS):
        day = first_day + timedelta(days=offset)
        if day == today:
            break
        for name in ("sneha", "imran", "rahul", "kavya"):
            chance = {"sneha": 0.8, "imran": 0.75, "rahul": 0.6, "kavya": 0.25}[name]
            if rng.random() < chance:
                add(
                    day,
                    9 + rng.randint(0, 1),
                    rng.randint(0, 59),
                    "login.success",
                    users[name],
                    name,
                )

    lock_day = today - timedelta(days=12)
    sneha = users["sneha"]
    for attempt in range(1, 6):
        add(
            lock_day,
            9,
            40 + attempt,
            "login.failed",
            sneha,
            "sneha",
            {"reason": "wrong password", "attempt": attempt},
        )
    add(lock_day, 9, 45, "account.locked", sneha, "sneha", {"minutes": 15})
    add(lock_day, 10, 3, "user.password_reset", admin, "sneha")
    add(lock_day, 10, 9, "login.success", sneha, "sneha")
    add(lock_day, 10, 10, "password.changed", sneha, "sneha")

    # 203.0.113.0/24 is reserved for documentation (RFC 5737), so this never names a real host.
    add(
        today - timedelta(days=3),
        22,
        47,
        "login.failed",
        None,
        "admin",
        {"reason": "unknown username"},
        username="admin",
        ip="203.0.113.94",
    )
    add(
        today - timedelta(days=3),
        22,
        48,
        "login.failed",
        None,
        "root",
        {"reason": "unknown username"},
        username="root",
        ip="203.0.113.94",
    )

    rahul = users["rahul"]
    add(
        today - timedelta(days=21),
        11,
        20,
        "product.updated",
        rahul,
        "STO-SS-0131",
        {"cost_price": ["3200.00", "3350.00"], "selling_price": ["3849.00", "3999.00"]},
    )
    add(
        today - timedelta(days=9),
        16,
        5,
        "product.updated",
        rahul,
        "PWR-UP-0401",
        {"reorder_level": [4, 5], "location": ["R5-B02", "R5-B01"]},
    )
    add(
        today - timedelta(days=5),
        12,
        41,
        "product.updated",
        users["imran"],
        "NET-CB-0230",
        {"location": ["R3-B06", "R3-B05"]},
    )
    add(
        today - timedelta(days=2),
        18,
        15,
        "user.updated",
        admin,
        "imran",
        {"email": [None, "imran@stockroom.local"]},
    )

    db.session.add_all(entries)
    for entry in entries:
        if entry.action == "login.success" and entry.user_id:
            user = users[entry.username]
            if user.last_login_at is None or entry.created_at > user.last_login_at:
                user.last_login_at = entry.created_at


def seed_demo_data(seed=42):
    rng = random.Random(seed)
    users, products = _create_catalogue()
    history = _History(users, products, rng)
    history.run()
    _seed_audit_log(users, rng)
    db.session.commit()
    return {
        "users": len(users),
        "products": len(products),
        "movements": history.count,
    }
