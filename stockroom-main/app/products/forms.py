from flask_wtf import FlaskForm
from sqlalchemy import select
from wtforms import (
    DecimalField,
    IntegerField,
    SelectField,
    StringField,
    SubmitField,
    TextAreaField,
)
from wtforms.validators import (
    DataRequired,
    InputRequired,
    Length,
    NumberRange,
    Optional,
    Regexp,
    ValidationError,
)

from ..extensions import db
from ..models import Category, Product, Supplier

SKU_PATTERN = r"^[A-Z]{3}-[A-Z]{2}-\d{4}$"

UNITS = [
    ("pcs", "Pieces"),
    ("box", "Box"),
    ("pack", "Pack"),
    ("ream", "Ream"),
    ("roll", "Roll"),
    ("set", "Set"),
]

# Fields staff may change on an existing product. Prices, SKU and the
# reorder level stay with managers.
STAFF_EDITABLE = {"location", "description"}


def _strip(value):
    return value.strip() if isinstance(value, str) else value


def _strip_upper(value):
    return value.strip().upper() if isinstance(value, str) else value


class ProductForm(FlaskForm):
    sku = StringField(
        "SKU",
        filters=[_strip_upper],
        validators=[
            DataRequired(),
            Regexp(SKU_PATTERN, message="Use the format ABC-DE-1234, e.g. ACC-KB-0012."),
        ],
    )
    name = StringField(
        "Product name", filters=[_strip], validators=[DataRequired(), Length(max=120)]
    )
    category_id = SelectField("Category", coerce=int, validators=[DataRequired()])
    supplier_id = SelectField("Preferred supplier", coerce=int, default=0)
    unit = SelectField("Unit", choices=UNITS)
    cost_price = DecimalField(
        "Cost price", places=2, validators=[InputRequired(), NumberRange(min=0, max=10_000_000)]
    )
    selling_price = DecimalField(
        "Selling price", places=2, validators=[InputRequired(), NumberRange(min=0, max=10_000_000)]
    )
    reorder_level = IntegerField(
        "Reorder level", validators=[InputRequired(), NumberRange(min=0, max=100_000)]
    )
    location = StringField(
        "Location", filters=[_strip_upper], validators=[Optional(), Length(max=30)]
    )
    description = TextAreaField(
        "Description", filters=[_strip], validators=[Optional(), Length(max=2000)]
    )
    submit = SubmitField("Save product")

    def __init__(self, *args, product=None, **kwargs):
        super().__init__(*args, **kwargs)
        self.product = product
        self.category_id.choices = [
            (c.id, c.name) for c in db.session.scalars(select(Category).order_by(Category.name))
        ]
        self.supplier_id.choices = [(0, "No preferred supplier")] + [
            (s.id, s.name) for s in db.session.scalars(select(Supplier).order_by(Supplier.name))
        ]

    def restrict_to(self, editable):
        for name in list(self._fields):
            if name not in editable and name not in ("csrf_token", "submit"):
                delattr(self, name)

    def validate_sku(self, field):
        existing = db.session.scalar(select(Product).where(Product.sku == field.data))
        if existing and (self.product is None or existing.id != self.product.id):
            raise ValidationError(f"{field.data} is already used by {existing.name}.")

    def validate_selling_price(self, field):
        cost = self.cost_price.data
        if cost is not None and field.data is not None and field.data < cost:
            raise ValidationError("Selling price can't be lower than the cost price.")
