from flask_wtf import FlaskForm
from sqlalchemy import func, select
from wtforms import StringField, SubmitField
from wtforms.validators import DataRequired, Email, Length, Optional, Regexp, ValidationError

from ..extensions import db
from ..models import Category, Supplier

GSTIN_PATTERN = r"^\d{2}[A-Z]{5}\d{4}[A-Z][A-Z\d]Z[A-Z\d]$"


def _strip(value):
    return value.strip() if isinstance(value, str) else value


def _unique_name(model, field, current):
    existing = db.session.scalar(select(model).where(func.lower(model.name) == field.data.lower()))
    if existing and (current is None or existing.id != current.id):
        raise ValidationError(f"'{existing.name}' already exists.")


class CategoryForm(FlaskForm):
    name = StringField("Name", filters=[_strip], validators=[DataRequired(), Length(max=60)])
    description = StringField(
        "Description", filters=[_strip], validators=[Optional(), Length(max=255)]
    )
    submit = SubmitField("Save category")

    def __init__(self, *args, category=None, **kwargs):
        super().__init__(*args, **kwargs)
        self.category = category

    def validate_name(self, field):
        _unique_name(Category, field, self.category)


class SupplierForm(FlaskForm):
    name = StringField(
        "Company name", filters=[_strip], validators=[DataRequired(), Length(max=120)]
    )
    contact_name = StringField(
        "Contact person", filters=[_strip], validators=[Optional(), Length(max=80)]
    )
    phone = StringField(
        "Phone",
        filters=[_strip],
        validators=[
            Optional(),
            Regexp(r"^\+?[\d\s-]{8,20}$", message="Enter a valid phone number."),
        ],
    )
    email = StringField(
        "Email", filters=[_strip], validators=[Optional(), Email(), Length(max=120)]
    )
    city = StringField("City", filters=[_strip], validators=[Optional(), Length(max=60)])
    gstin = StringField(
        "GSTIN",
        filters=[lambda v: v.strip().upper() if isinstance(v, str) else v],
        validators=[
            Optional(),
            Regexp(GSTIN_PATTERN, message="GSTIN should look like 36ABCDE1234F1Z5."),
        ],
    )
    submit = SubmitField("Save supplier")

    def __init__(self, *args, supplier=None, **kwargs):
        super().__init__(*args, **kwargs)
        self.supplier = supplier

    def validate_name(self, field):
        _unique_name(Supplier, field, self.supplier)
