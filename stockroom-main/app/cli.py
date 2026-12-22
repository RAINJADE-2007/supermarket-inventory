import re

import click
from sqlalchemy import func, inspect, select

from .auth.forms import password_problem
from .extensions import db
from .models import Role, User


def register_commands(app):
    @app.cli.command("seed")
    @click.option("--reset", is_flag=True, help="Delete all existing data first.")
    def seed(reset):
        """Load demo users, catalogue and 60 days of stock history."""
        from .seed import clear_all, seed_demo_data

        if not inspect(db.engine).has_table("users"):
            raise click.ClickException("Tables not found. Run `flask db upgrade` first.")
        has_data = db.session.scalar(select(func.count(User.id)))
        if has_data and not reset:
            raise click.ClickException(
                "The database already has data. Use `flask seed --reset` to wipe it and reseed."
            )
        if reset:
            clear_all()
        counts = seed_demo_data()
        click.echo(
            f"Seeded {counts['users']} users, {counts['products']} products and "
            f"{counts['movements']} stock movements."
        )

    @app.cli.command("create-admin")
    @click.option("--username", prompt=True)
    @click.option("--name", "full_name", prompt="Full name")
    @click.password_option(help="Prompted for (with confirmation) if omitted.")
    def create_admin(username, full_name, password):
        """Create an admin account, e.g. for a fresh production database."""
        username = username.strip().lower()
        if not re.fullmatch(r"[a-z0-9_.]{3,40}", username):
            raise click.BadParameter(
                "3-40 lowercase letters, numbers, dots or underscores.", param_hint="username"
            )
        if db.session.scalar(select(User.id).where(User.username == username)):
            raise click.ClickException(f"User '{username}' already exists.")
        problem = password_problem(password, username)
        if problem:
            raise click.BadParameter(problem, param_hint="password")

        user = User(username=username, full_name=full_name.strip(), role=Role.ADMIN)
        user.set_password(password)
        db.session.add(user)
        db.session.commit()
        click.echo(f"Admin '{username}' created.")
