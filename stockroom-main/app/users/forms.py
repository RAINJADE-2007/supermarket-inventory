from flask_wtf import FlaskForm
from sqlalchemy import select
from wtforms import PasswordField, SelectField, StringField, SubmitField
from wtforms.validators import DataRequired, Email, Length, Optional, Regexp, ValidationError

from ..auth.forms import password_problem
from ..extensions import db
from ..models import Role, User


def _strip(value):
    return value.strip() if isinstance(value, str) else value


def _strip_lower(value):
    return value.strip().lower() if isinstance(value, str) else value


class UserEditForm(FlaskForm):
    full_name = StringField(
        "Full name", filters=[_strip], validators=[DataRequired(), Length(max=80)]
    )
    email = StringField(
        "Email", filters=[_strip], validators=[Optional(), Email(), Length(max=120)]
    )
    role = SelectField("Role", choices=Role.CHOICES)
    submit = SubmitField("Save user")


class UserCreateForm(UserEditForm):
    username = StringField(
        "Username",
        filters=[_strip_lower],
        validators=[
            DataRequired(),
            Length(min=3, max=40),
            Regexp(
                r"^[a-z0-9_.]+$",
                message="Use lowercase letters, numbers, dots or underscores.",
            ),
        ],
    )
    password = PasswordField("Temporary password", validators=[DataRequired(), Length(max=128)])
    submit = SubmitField("Create user")

    def validate_username(self, field):
        if db.session.scalar(select(User.id).where(User.username == field.data)):
            raise ValidationError("That username is taken.")

    def validate_password(self, field):
        problem = password_problem(field.data, self.username.data or "")
        if problem:
            raise ValidationError(problem)


class ResetPasswordForm(FlaskForm):
    password = PasswordField("Temporary password", validators=[DataRequired(), Length(max=128)])
    submit = SubmitField("Set password")
