import re

from flask_login import current_user
from flask_wtf import FlaskForm
from wtforms import BooleanField, PasswordField, StringField, SubmitField
from wtforms.validators import DataRequired, EqualTo, Length, ValidationError

PASSWORD_HINT = "At least 8 characters, with an uppercase letter, a lowercase letter and a number."


def password_problem(password, username=""):
    """Return why a password is too weak, or None if it's acceptable."""
    if len(password) < 8:
        return "Use at least 8 characters."
    if not re.search(r"[A-Z]", password) or not re.search(r"[a-z]", password):
        return "Mix uppercase and lowercase letters."
    if not re.search(r"\d", password):
        return "Include at least one number."
    if username and username.lower() in password.lower():
        return "Don't include your username in the password."
    return None


class LoginForm(FlaskForm):
    username = StringField("Username", validators=[DataRequired(), Length(max=40)])
    password = PasswordField("Password", validators=[DataRequired(), Length(max=128)])
    remember = BooleanField("Keep me signed in")
    submit = SubmitField("Sign in")


class ChangePasswordForm(FlaskForm):
    current_password = PasswordField("Current password", validators=[DataRequired()])
    new_password = PasswordField("New password", validators=[DataRequired(), Length(max=128)])
    confirm = PasswordField(
        "Confirm new password",
        validators=[DataRequired(), EqualTo("new_password", "Passwords don't match.")],
    )
    submit = SubmitField("Update password")

    def validate_new_password(self, field):
        problem = password_problem(field.data, current_user.username)
        if problem:
            raise ValidationError(problem)
        if field.data == self.current_password.data:
            raise ValidationError("Pick a password different from the current one.")
