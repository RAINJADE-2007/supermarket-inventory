from flask_wtf import FlaskForm
from sqlalchemy import select
from wtforms import (
    IntegerField,
    RadioField,
    SelectField,
    StringField,
    SubmitField,
    TextAreaField,
)
from wtforms.validators import InputRequired, Length, NumberRange, Optional

from ..extensions import db
from ..models import AdjustReason, Category, MovementType, Product, Supplier


class MovementForm(FlaskForm):
    kind = RadioField("Movement type", default=MovementType.OUT)
    product_id = SelectField("Product", coerce=int, default=0)
    quantity = IntegerField(
        "Quantity",
        validators=[
            InputRequired(message="Enter a quantity."),
            NumberRange(min=-100_000, max=100_000),
        ],
    )
    supplier_id = SelectField("Supplier", coerce=int, default=0)
    reference = StringField("Invoice / reference no.", validators=[Optional(), Length(max=60)])
    reason = SelectField(
        "Reason",
        choices=[("", "Choose a reason")] + list(AdjustReason.LABELS.items()),
        default="",
    )
    note = TextAreaField("Note", validators=[Optional(), Length(max=255)])
    submit = SubmitField("Record movement")

    def __init__(self, *args, allow_adjust=False, **kwargs):
        super().__init__(*args, **kwargs)
        kinds = [MovementType.IN, MovementType.OUT, MovementType.RETURN]
        if allow_adjust:
            kinds.append(MovementType.ADJUST)
        self.kind.choices = [(k, MovementType.LABELS[k]) for k in kinds]

        self.products = db.session.scalars(
            select(Product)
            .join(Product.category)
            .where(Product.is_active.is_(True))
            .order_by(Category.name, Product.name)
        ).all()
        self.product_id.choices = [(0, "Choose a product")] + [
            (p.id, f"{p.sku} - {p.name}") for p in self.products
        ]
        self.supplier_id.choices = [(0, "Choose a supplier")] + [
            (s.id, s.name) for s in db.session.scalars(select(Supplier).order_by(Supplier.name))
        ]

    def validate(self, extra_validators=None):
        valid = super().validate(extra_validators)
        kind, qty = self.kind.data, self.quantity.data

        if not self.product_id.data:
            self.product_id.errors.append("Pick a product.")
            valid = False

        if qty is not None:
            if kind == MovementType.ADJUST:
                if qty == 0:
                    self.quantity.errors.append("An adjustment has to change the quantity.")
                    valid = False
                elif self.reason.data in AdjustReason.DECREASE_ONLY and qty > 0:
                    self.quantity.errors.append(
                        "Damaged or lost stock reduces the quantity. "
                        "Enter a negative number, e.g. -2."
                    )
                    valid = False
            elif qty < 1:
                self.quantity.errors.append("Quantity must be at least 1.")
                valid = False

        if kind == MovementType.ADJUST and not self.reason.data:
            self.reason.errors.append("Adjustments need a reason.")
            valid = False

        if kind == MovementType.IN:
            if not self.supplier_id.data:
                self.supplier_id.errors.append("Pick the supplier this stock came from.")
                valid = False
            if not (self.reference.data or "").strip():
                self.reference.errors.append("Enter the supplier invoice or challan number.")
                valid = False

        return valid
