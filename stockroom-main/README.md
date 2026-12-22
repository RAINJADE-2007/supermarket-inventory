# Stockroom: Inventory Management System

A Flask web app for running the stock room of a small electronics and computer-accessories store, with live stock levels, role-based access, low-stock alerts and a full transaction log.

![Python](https://img.shields.io/badge/Python-3.11%2B-3776AB?logo=python&logoColor=white)
![Flask](https://img.shields.io/badge/Flask-3.1-000000?logo=flask&logoColor=white)
![SQLite](https://img.shields.io/badge/SQLite-default-003B57?logo=sqlite&logoColor=white)
![License: MIT](https://img.shields.io/badge/License-MIT-2f7d4f.svg)

![Stockroom dashboard with KPI bin labels, a daily stock in vs stock out chart and stock value by category](docs/screenshots/dashboard.png)

I built Stockroom during my B.Tech to understand what a "simple CRUD app" actually needs once real people use it: who is allowed to change what, how you stop stock from quietly going negative, and how you can tell later who changed a price. The demo data models an electronics shop in Hyderabad with 61 products in 8 categories, 6 suppliers and two months of sales history.

## Features

- **Live dashboard**: five KPI tiles (stock value at cost, active SKUs, low stock, out of stock and today's movements), a chart of units received vs issued per day over the last 30 days, stock value by category, a ranked list of the five fastest-moving products, recent activity and the items that need reordering. Everything refreshes from a JSON endpoint every 10 seconds without a page reload, with a "Live · updated 12s ago" indicator that switches to "Connection lost" if a refresh fails. A stock-out recorded in one browser tab shows up on the dashboard in another.
- **Products**: SKU-validated catalogue (`ACC-KB-0012` style) with search, category/supplier/stock-status filters, sortable columns and pagination. Each product has a detail page with a shelf tag (rack/bin location, quantity on hand and a barcode of the SKU), a 60-day stock-level chart against its reorder level, and its recent movement history. Products are archived, never hard-deleted.
- **Stock movements**: stock in (supplier and invoice number required), stock out, customer returns and adjustments for damage, loss or count corrections (managers only, reason required). Each one records quantity before and after, the user and the time. A quick-entry dialog on the product page records movements over AJAX.
- **Low-stock alerts**: a bell in the top bar with a count and dropdown, a count badge in the sidebar, an alerts page sorted by urgency (out of stock first) with a suggested order quantity based on the last 30 days of sales, a dashboard panel, and a warning as soon as a movement pushes an item to its reorder level.
- **Transaction log**: filter by date range, movement type, product and user; export the filtered view to CSV.
- **Reports**: inventory valuation by category at cost and at selling price with potential margin, a stock-health summary, a print-friendly layout, and CSV exports of all products and all movements.
- **Users and audit log**: admins create accounts (there is no public sign-up), change roles, deactivate users and reset passwords. Sign-ins, failed attempts, lockouts, user changes and product edits are logged with old and new values and the IP address.
- **Local formatting**: amounts in rupees with Indian digit grouping (₹10,40,210.00) and all times in IST.

## Roles and permissions

| Action | Admin | Manager | Staff |
| --- | :---: | :---: | :---: |
| View dashboard, products, alerts, transaction log | Yes | Yes | Yes |
| Record stock in, stock out and returns | Yes | Yes | Yes |
| Edit a product's location and notes | Yes | Yes | Yes |
| Create products, edit names, prices and reorder levels | Yes | Yes | - |
| Archive and restore products | Yes | Yes | - |
| Stock adjustments (damaged, lost, count correction) | Yes | Yes | - |
| Add, edit and delete categories and suppliers | Yes | Yes | - |
| Reports and CSV exports | Yes | Yes | - |
| Manage users, roles and passwords | Yes | - | - |
| View the audit log | Yes | - | - |

Every rule is enforced on the server. The UI hides controls a role can't use, but requesting the URL directly still returns a 403 page (or a JSON 403 from the API).

## Screenshots

The interface is styled like a warehouse floor, with my own stylesheet layered on Bootstrap: a concrete-grey background, a near-black sidebar whose sections are lettered like aisle signs, signal yellow for primary actions and the current page, and square corners throughout. Low-stock items are marked with yellow-and-black hazard tape and out-of-stock items with red-and-white stripes. The STOCKROOM sign and aisle letters use a stencil face (Big Shoulders Stencil Display), headings and body text use Archivo, large figures use Big Shoulders Display, and SKUs, quantities and dates use Chivo Mono. The dashboard KPIs are drawn as bin labels and each product has a shelf tag, both carrying Code 128 barcodes rendered with the Libre Barcode 128 font. Below 992px the sidebar becomes an off-canvas menu.

| Products | Product detail |
| --- | --- |
| ![Products list with stock-status filters, SKU labels and status tags](docs/screenshots/products-list.png) | ![Product detail with a 60-day stock-level chart and the shelf tag showing location, quantity on hand and SKU barcode](docs/screenshots/product-detail.png) |
| **Recording a movement** | **Low-stock alerts** |
| ![Stock movement form with the four movement types](docs/screenshots/record-movement.png) | ![Alerts sorted by urgency with level gauges and suggested order quantities](docs/screenshots/low-stock-alerts.png) |

More in [`docs/screenshots`](docs/screenshots): users and roles, transaction log, audit log, valuation report, sign-in page and the mobile layout.

## Tech stack

- **Backend:** Python 3.11+, Flask 3.1, Flask-SQLAlchemy with SQLAlchemy 2 style models, Flask-Migrate (Alembic), Flask-Login, Flask-WTF
- **Database:** SQLite by default, configurable through `DATABASE_URL`
- **Frontend:** Jinja templates, Bootstrap 5.3 and Bootstrap Icons with my own stylesheet on top, Chart.js 4 and a small amount of vanilla JavaScript. Fonts (Archivo, Big Shoulders Display, Big Shoulders Stencil Display, Chivo Mono, Libre Barcode 128) load from Google Fonts.
- **Tests:** pytest

## Getting started

### Prerequisites

Python 3.11 or newer and Git. The fonts and the Bootstrap and Chart.js files load from Google Fonts and jsDelivr, so the browser needs internet access for the pages to render as shown.

### Install

```bash
git clone https://github.com/preransai/stockroom.git
cd stockroom
python -m venv .venv
```

Activate the virtual environment:

```bash
# Windows (PowerShell)
.venv\Scripts\Activate.ps1

# Windows (Command Prompt)
.venv\Scripts\activate.bat

# macOS / Linux
source .venv/bin/activate
```

Install the dependencies:

```bash
pip install -r requirements.txt
```

### Configure

`.flaskenv` already points Flask at the app (`FLASK_APP=app`) and turns on debug mode, so no extra setup is needed for local use. To change anything below, copy `.env.example` to `.env` and edit it. Flask loads both files through python-dotenv, and `.env` is git-ignored.

| Variable | Default | Purpose |
| --- | --- | --- |
| `APP_CONFIG` | `development` | `development` or `production` |
| `SECRET_KEY` | `dev-insecure-key` | Signs sessions and CSRF tokens. Required when `APP_CONFIG=production`. |
| `DATABASE_URL` | SQLite at `instance/stockroom.db` | Any SQLAlchemy database URL |
| `STORE_LABEL` | `Hyderabad store` | Store name shown under the STOCKROOM sign in the sidebar and on the sign-in page |

### Run

Create the database, load the demo data and start the development server:

```bash
flask db upgrade
flask seed
flask run
```

Then open http://127.0.0.1:5000 and sign in with one of the demo accounts.

### Demo accounts

| Role | Username | Password |
| --- | --- | --- |
| Admin | `kavya` | `Demo@2026` |
| Manager | `rahul` | `Demo@2026` |
| Staff | `sneha` | `Demo@2026` |
| Staff | `imran` | `Demo@2026` |

The demo accounts skip the forced password change so you can look around straight away. Accounts created from the Users page don't.

Other commands:

```bash
flask seed --reset    # wipe everything and reseed
flask create-admin    # create an admin account, e.g. on a fresh database (prompts for details)
```

The app only uses portable SQLAlchemy queries, so pointing `DATABASE_URL` at PostgreSQL or MySQL (and installing the driver) should work, but I have only developed and tested it on SQLite.

## Running tests

With the virtual environment active, from the `stockroom` folder:

```bash
pytest
```

The suite uses an in-memory SQLite database with CSRF turned off, except for one test that turns it back on to check both form and AJAX protection. The tests cover login, lockout and the forced password change, the permission rules for each role, the stock service (every movement type, negative stock, rollback on failure), low-stock detection, product validation, the JSON API, last-admin protection, security headers, the rupee formatting, the Code 128 barcode helper and the page elements the dashboard JavaScript relies on.

## Project structure

```
stockroom/
├── app/
│   ├── __init__.py       # app factory, error pages, security headers
│   ├── config.py         # development / testing / production settings
│   ├── extensions.py     # db, migrate, login manager, CSRF
│   ├── models.py         # User, Category, Supplier, Product, StockMovement, AuditLog
│   ├── inventory.py      # stock service: record_movement(), low-stock queries
│   ├── decorators.py     # @role_required
│   ├── audit.py          # record_audit() helper
│   ├── filters.py        # ₹ formatting, IST dates, Code 128 barcode strings
│   ├── utils.py          # IST helpers, safe redirects, CSV export
│   ├── cli.py            # flask seed, flask create-admin
│   ├── seed.py           # replays 60 days of demo history
│   ├── seed_data.py      # demo users, categories, suppliers and products
│   ├── auth/  dashboard/  products/  stock/  catalog/  users/  reports/  api/
│   ├── templates/
│   └── static/           # css/app.css, js/*.js, img/favicon.svg
├── migrations/           # Alembic, initial schema
├── tests/
├── docs/screenshots/
├── .env.example
├── .flaskenv
├── pyproject.toml        # ruff, black and pytest settings
└── requirements.txt
```

Each folder under `app/` with a `routes.py` is a blueprint; the ones with forms keep them next to their routes in `forms.py`.

## How it works

### One way to change stock

Quantities only ever change inside `record_movement()` in `app/inventory.py`. The product form has no quantity field at all; a new product starts at zero and gets its opening stock through a stock-in.

The service doesn't read the quantity, check it in Python and write it back, because two people selling the last unit at the same moment could both pass that check. Instead it runs a single guarded update:

```sql
UPDATE products SET quantity = quantity + :change
WHERE id = :id AND quantity + :change >= 0
```

If no row matches, there wasn't enough stock and the user gets a clear error. In the same transaction it inserts the `StockMovement` row with `qty_before` and `qty_after`; if anything fails, both are rolled back. A `CHECK (quantity >= 0)` constraint on the table is the last line of defence.

### Why movements can't be edited or deleted

The movement table works like a ledger. Every row's `qty_before` is the previous row's `qty_after`, so the history adds up exactly to the current quantity. If a past row could be edited, that chain breaks and nobody can tell what really happened. So there is no edit or delete for movements, for any role. A mistake is fixed by recording an adjustment that reverses it, and both rows stay visible. One of the tests replays the full demo history and checks the chain is unbroken for every product.

### Live updates

The dashboard polls `/api/dashboard` every 10 seconds and updates the KPI tiles, both charts, the fastest-moving list, the activity feed and the reorder list in place; changed numbers briefly highlight. Other pages poll the lighter `/api/alerts` endpoint to keep the bell and sidebar counts current. Polling pauses while the tab is hidden and refreshes immediately when you come back.

I went with polling over Server-Sent Events or WebSockets because it works the same on the Flask dev server and any WSGI server, and doesn't hold a connection open per tab. For one store, ten seconds is close enough to real time.

### Role checks

Roles are ranked `staff < manager < admin`. `@role_required("manager")` wraps `login_required` and returns 403 unless the user's role is at least manager. Templates use the same rule (`current_user.has_role(...)`) to hide buttons and menu items. For product edits by staff, the form drops every field except location and notes on the server, so posting a new price anyway does nothing; there's a test for that.

### Security

- Passwords are hashed with Werkzeug (scrypt). Admin-created and reset accounts must set their own password on first sign-in, with strength rules (8+ characters, upper and lower case, a number, not containing the username).
- Five wrong passwords lock the account for 15 minutes. Unknown usernames get the same message and take about as long as real ones, so the login form doesn't reveal which usernames exist.
- CSRF tokens on every form through Flask-WTF, and on AJAX POSTs through the `X-CSRFToken` header. Logout is a POST too.
- The `?next=` redirect after login only accepts local paths, so it can't be used as an open redirect.
- Database access goes through the SQLAlchemy ORM only, and Jinja autoescaping is on everywhere.
- Every response gets security headers from an `after_request` hook: a Content Security Policy allowing only this site, jsDelivr and Google Fonts (no inline scripts or styles), `X-Frame-Options: DENY`, `X-Content-Type-Options: nosniff`, `Referrer-Policy` and `Permissions-Policy`. The jsDelivr files are pinned to exact versions with Subresource Integrity hashes.
- Session and remember-me cookies are `HttpOnly` and `SameSite=Lax`, plus `Secure` (and HSTS) in the production config. The production config refuses to start without a `SECRET_KEY`.
- Deactivating a user ends their existing session on their next request, not just future logins.
- CSV exports prefix cells starting with `=`, `+`, `-` or `@` so spreadsheet apps don't run them as formulas.

## What I'd improve next

- **Purchase orders.** The alerts page already suggests order quantities; turning those into purchase orders and receiving stock against them would replace free-typed invoice numbers.
- **Push instead of poll.** With many people on the dashboard, Server-Sent Events would be lighter than every tab asking the server every 10 seconds.
- **More than one location.** Stock is a single number per product right now; a second warehouse would need per-location quantities and transfers.
- **CI against PostgreSQL.** Running the tests on Postgres in GitHub Actions would back up the claim that it isn't tied to SQLite.
- **Rate limiting by IP.** Lockout works per account; a limit per IP address would also slow down someone trying many usernames.

## License

MIT, see [LICENSE](LICENSE).

No third-party files are bundled in this repository. Bootstrap, Bootstrap Icons and Chart.js (all MIT) load from jsDelivr, and the fonts (Archivo, Big Shoulders Display, Big Shoulders Stencil Display, Chivo Mono and Libre Barcode 128, all under the SIL Open Font License) load from Google Fonts at runtime.
