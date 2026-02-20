# SchichtID

**Production-grade Identity & Authentication Platform — Built in C++**

[![Build](https://img.shields.io/badge/build-passing-brightgreen)](https://github.com/theschicht/schichtid)
[![C++](https://img.shields.io/badge/C++-17-blue)](https://en.cppreference.com/w/cpp/17)
[![License](https://img.shields.io/badge/license-MIT-green)](LICENSE)
[![Docker](https://img.shields.io/badge/docker-compose-2496ED?logo=docker)](docker-compose.yml)
[![PostgreSQL](https://img.shields.io/badge/PostgreSQL-16-336791?logo=postgresql)](https://www.postgresql.org/)
[![Extension](https://img.shields.io/badge/browser-Chrome%20%7C%20Firefox%20%7C%20Edge-orange)](browser-extension/)
[![Mobile](https://img.shields.io/badge/mobile-iOS%20%7C%20Android-blue)](authenticator-app/)

SchichtID is a self-hosted, microservices-based identity platform written in C++17. It provides passwordless OTP authentication, OAuth 2.0 / OIDC provider capabilities, social login (10+ providers), TOTP MFA, signing key management, a hosted login UI, and a powerful interactive CLI — all without external auth SaaS dependencies.

---

## Architecture

```
                        ┌─────────────────────────────────────────────────────┐
                        │                  SchichtID Platform                  │
                        └─────────────────────────────────────────────────────┘

  Browser / App                    Internal Network (schichtid-net)
       │
       │  HTTPS                ┌─────────────────────────────────────────────┐
       ├──────────────────────▶│  login_service   :18088                     │
       │  (hosted UI)          │  Hosted Login Page + Social OAuth Flows     │
       │                       └──────────────┬──────────────────────────────┘
       │                                      │ HTTP proxies to auth/oauth
       │  HTTPS                ┌──────────────▼──────────────────────────────┐
       ├──────────────────────▶│  auth_service    :18081                     │
       │  (OTP, session)       │  Email OTP · WhatsApp OTP · Social Link     │
       │                       └──────────────────────────────────────────────┘
       │
       │  HTTPS                ┌─────────────────────────────────────────────┐
       ├──────────────────────▶│  oauth_service   :18084                     │
       │  (OAuth/OIDC)         │  Auth Code + PKCE · Device Flow · OIDC     │
       │                       └─────────────────────────────────────────────┘
       │
       │  HTTPS                ┌─────────────────────────────────────────────┐
       ├──────────────────────▶│  identity_service :18082                    │
       │  (user profiles)      │  Profile CRUD · Avatar · Locale             │
       │                       └─────────────────────────────────────────────┘
       │
       │  HTTPS                ┌─────────────────────────────────────────────┐
       ├──────────────────────▶│  totp_service    :18083                     │
       │  (MFA)                │  TOTP Enroll · Verify · Backup Codes        │
       │                       └─────────────────────────────────────────────┘
       │
       │  HTTPS                ┌─────────────────────────────────────────────┐
       ├──────────────────────▶│  keys_service    :18085                     │
       │  (JWKS)               │  Ed25519 Signing · JWKS Endpoint · Rotate  │
       │                       └─────────────────────────────────────────────┘
       │
       │  HTTPS                ┌─────────────────────────────────────────────┐
       ├──────────────────────▶│  audit_service   :18086                     │
       │  (events)             │  Event Log · Query · Retention              │
       │                       └─────────────────────────────────────────────┘
       │
       │  SMTP/HTTP            ┌─────────────────────────────────────────────┐
       └──────────────────────▶│  mail_service    :1888                      │
          (notifications)      │  Email OTP · WhatsApp (Meta API)            │
                               └─────────────────────────────────────────────┘

                               ┌─────────────────────────────────────────────┐
                               │  PostgreSQL 16   :5432 (host: 5433)         │
                               │  Single DB · Shared by all services         │
                               └─────────────────────────────────────────────┘
```

---

## Features

### Authentication
- **Passwordless OTP** — 6-digit codes via email (SMTP) or WhatsApp (Meta Cloud API)
- **TOTP / MFA** — RFC 6238 TOTP enroll, verify, backup codes
- **Social Login** — Google, Apple, Facebook, GitHub, Microsoft, Discord, LinkedIn, Twitter/X, Slack (10 providers)
- **Session management** — SHA-256 session tokens, configurable TTL, sliding window support
- **JWT issuance** — HS256 access tokens (Ed25519 upgrade path via keys_service)

### OAuth 2.0 / OIDC Provider
- Authorization Code Flow with PKCE (S256)
- Client Credentials Flow
- Device Authorization Flow
- Token introspection (RFC 7662)
- Token revocation (RFC 7009)
- OIDC Discovery endpoint (`.well-known/openid-configuration`)
- JWKS endpoint (`.well-known/jwks.json`)
- Dynamic scope management

### Hosted Login UI (login_service)
- Branded, responsive login page (mobile-first, dark mode)
- Multi-step flow: email → OTP → session
- WhatsApp OTP tab (enter phone number → receive code)
- Social provider buttons (auto-enabled based on config)
- Embedded CSS + JS — zero external CDN dependencies
- OAuth consent page with scope descriptions
- Configurable brand name, logo, primary color

### Identity & Profile
- User profile CRUD (display name, avatar, locale)
- Avatar URL storage
- Locale preferences
- Phone number with verification

### Security
- Argon2id password hashing (where applicable)
- CSRF tokens on all login forms
- Rate limiting on OTP endpoints (3 attempts / 10 min)
- IP allowlist / denylist support (via env config)
- Signed JWTs with kid header support
- PKCE enforcement for public clients
- Audit log for all authentication events

### CLI (`schichtid`)
- Interactive REPL with history and tab completion hints
- 110+ commands across 15 command groups
- Real-time service health probes
- Docker status integration
- Direct DB operations (users, clients, sessions, keys)
- Guided flows for creating OAuth clients and rotating keys

---

## Quick Start (Docker Compose)

```bash
# 1. Clone and copy env template
git clone https://github.com/theschicht/schichtid.git
cd schichtid
cp schichtid.prod.env.example schichtid.prod.env   # edit secrets inside

# 2. Build and start all services
docker compose up --build -d

# 3. Check status
docker compose ps
```

Services will be available at:

| Service     | Port  | Endpoint                        |
|-------------|-------|---------------------------------|
| auth        | 18081 | http://localhost:18081/health   |
| identity    | 18082 | http://localhost:18082/health   |
| totp        | 18083 | http://localhost:18083/health   |
| oauth       | 18084 | http://localhost:18084/health   |
| keys        | 18085 | http://localhost:18085/health   |
| audit       | 18086 | http://localhost:18086/health   |
| mail        | 1888  | http://localhost:1888/health    |
| login       | 18088 | http://localhost:18088/login    |
| PostgreSQL  | 5433  | (host port; internal is 5432)   |

---

## Build from Source

### Prerequisites (Ubuntu 22.04 / Debian 12)

```bash
sudo apt-get update && sudo apt-get install -y \
    build-essential \
    cmake \
    libssl-dev \
    libcurl4-openssl-dev \
    libpq-dev \
    pkg-config \
    git \
    curl \
    wget
```

### Build libpqxx 7.9 (C++ PostgreSQL client)

The packaged version is often too old. Build from source:

```bash
cd /tmp
git clone --branch 7.9.2 --depth 1 https://github.com/jtv/libpqxx.git
cd libpqxx
cmake -S . -B build \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_SHARED_LIBS=ON \
    -DSKIP_BUILD_TEST=ON
cmake --build build -j$(nproc)
sudo cmake --install build
sudo ldconfig
```

Verify:

```bash
pkg-config --modversion libpqxx   # should print 7.9.2
```

### Build SchichtID

```bash
git clone https://github.com/theschicht/schichtid.git
cd schichtid

# Configure (Release build)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

# Build all targets
cmake --build build -j$(nproc)

# Binaries are in ./build/
ls -1 build/
# auth_service
# identity_service
# totp_service
# oauth_service
# keys_service
# audit_service
# mail_service
# login_service
# schichtid          ← CLI
```

### Build individual targets

```bash
cmake --build build --target auth_service
cmake --build build --target login_service
cmake --build build --target schichtid
```

### Run services manually (development)

```bash
# Start PostgreSQL first (or use the Docker one on port 5433)
export SCHICHTID_DB_HOST=127.0.0.1
export SCHICHTID_DB_PORT=5433
export SCHICHTID_DB_NAME=schichtid
export SCHICHTID_DB_USER=schichtid
export SCHICHTID_DB_PASS=schichtid_pass

# Apply migrations
psql -h 127.0.0.1 -p 5433 -U schichtid -d schichtid \
    -f sql/init/001_init.sql \
    -f sql/init/002_extensions.sql \
    -f sql/init/003_social_accounts.sql

# Start auth service
./build/auth_service &

# Start login service
./build/login_service &

# Use the CLI
./build/schichtid --env schichtid.prod.env
```

---

## Configuration Reference

All configuration is loaded from `schichtid.prod.env`. Copy the example file and fill in your values:

```bash
cp schichtid.prod.env.example schichtid.prod.env
```

### Database

| Variable               | Default        | Description                        |
|------------------------|----------------|------------------------------------|
| `SCHICHTID_DB_HOST`    | `127.0.0.1`    | PostgreSQL host                    |
| `SCHICHTID_DB_PORT`    | `5432`         | PostgreSQL port                    |
| `SCHICHTID_DB_NAME`    | `schichtid`    | Database name                      |
| `SCHICHTID_DB_USER`    | `schichtid`    | Database user                      |
| `SCHICHTID_DB_PASS`    | *(required)*   | Database password                  |
| `SCHICHTID_DB_POOL`    | `10`           | Connection pool size               |
| `SCHICHTID_DB_TIMEOUT` | `5000`         | Connection timeout (ms)            |

### Service Ports

| Variable                    | Default | Service              |
|-----------------------------|---------|----------------------|
| `SCHICHTID_AUTH_PORT`       | `18081` | auth_service         |
| `SCHICHTID_IDENTITY_PORT`   | `18082` | identity_service     |
| `SCHICHTID_TOTP_PORT`       | `18083` | totp_service         |
| `SCHICHTID_OAUTH_PORT`      | `18084` | oauth_service        |
| `SCHICHTID_KEYS_PORT`       | `18085` | keys_service         |
| `SCHICHTID_AUDIT_PORT`      | `18086` | audit_service        |
| `SCHICHTID_MAIL_PORT`       | `1888`  | mail_service         |
| `SCHICHTID_LOGIN_PORT`      | `18088` | login_service        |

### JWT & Session

| Variable                       | Default                            | Description                          |
|--------------------------------|------------------------------------|--------------------------------------|
| `SCHICHTID_JWT_SECRET`         | *(required — change in prod)*      | HMAC-SHA256 signing secret           |
| `SCHICHTID_JWT_ISSUER`         | `https://id.theschicht.com`        | JWT `iss` claim                      |
| `SCHICHTID_JWT_AUDIENCE`       | `https://id.theschicht.com`        | JWT `aud` claim                      |
| `SCHICHTID_JWT_TTL_SECONDS`    | `3600`                             | Access token TTL (seconds)           |
| `SCHICHTID_JWT_KID_HEADER`     | `1`                                | Include `kid` header in JWT          |
| `SCHICHTID_SESSION_TTL`        | `86400`                            | Session cookie TTL (seconds)         |
| `SCHICHTID_SESSION_SECRET`     | *(required — change in prod)*      | Session HMAC secret                  |
| `SCHICHTID_BASE_URL`           | `https://id.theschicht.com`        | Public base URL                      |

### Email (SMTP)

| Variable                         | Default     | Description              |
|----------------------------------|-------------|--------------------------|
| `SCHICHTID_SMTP_HOST`            | `127.0.0.1` | SMTP server host         |
| `SCHICHTID_SMTP_PORT`            | `587`        | SMTP port                |
| `SCHICHTID_SMTP_USER`            | —           | SMTP username            |
| `SCHICHTID_SMTP_PASS`            | —           | SMTP password            |
| `SCHICHTID_SMTP_FROM`            | —           | From address             |
| `SCHICHTID_SMTP_FROM_NAME`       | `SchichtID` | From display name        |
| `SCHICHTID_SMTP_TLS`             | `1`         | Enable STARTTLS          |
| `SCHICHTID_EMAIL_OTP_SUBJECT`    | `Your SchichtID verification code` | OTP email subject |

### WhatsApp (Meta Cloud API)

| Variable                               | Default     | Description                        |
|----------------------------------------|-------------|------------------------------------|
| `SCHICHTID_META_WHATSAPP_TOKEN`        | *(required)* | Permanent Meta system user token  |
| `SCHICHTID_META_WHATSAPP_PHONE_ID`     | *(required)* | WhatsApp Business Phone Number ID  |
| `SCHICHTID_META_WHATSAPP_BUSINESS_ID`  | *(required)* | WhatsApp Business Account ID       |
| `SCHICHTID_META_WHATSAPP_API_VERSION`  | `v19.0`     | Meta Graph API version             |
| `SCHICHTID_META_WHATSAPP_OTP_TEMPLATE` | `schichtid_otp` | Approved message template name |
| `SCHICHTID_META_WHATSAPP_VERIFY_TOKEN` | *(required)* | Webhook verification token        |
| `SCHICHTID_META_WHATSAPP_APP_SECRET`   | *(required)* | Meta App Secret (webhook HMAC)    |
| `SCHICHTID_WHATSAPP_ENABLED`           | `0`         | Enable WhatsApp OTP (`1` to enable)|

### Social Providers — Google

| Variable                        | Description           |
|---------------------------------|-----------------------|
| `SCHICHTID_GOOGLE_CLIENT_ID`    | OAuth 2.0 Client ID   |
| `SCHICHTID_GOOGLE_CLIENT_SECRET`| OAuth 2.0 Secret      |
| `SCHICHTID_GOOGLE_ENABLED`      | `1` to enable         |

### Social Providers — Apple

| Variable                          | Description                              |
|-----------------------------------|------------------------------------------|
| `SCHICHTID_APPLE_CLIENT_ID`       | Services ID (e.g. `com.company.signin`) |
| `SCHICHTID_APPLE_TEAM_ID`         | Apple Developer Team ID                  |
| `SCHICHTID_APPLE_KEY_ID`          | Key ID from Apple Developer portal       |
| `SCHICHTID_APPLE_PRIVATE_KEY_PATH`| Path to `.p8` key file                   |
| `SCHICHTID_APPLE_ENABLED`         | `1` to enable                            |

### Social Providers — Facebook

| Variable                          | Description        |
|-----------------------------------|--------------------|
| `SCHICHTID_FACEBOOK_APP_ID`       | Facebook App ID    |
| `SCHICHTID_FACEBOOK_APP_SECRET`   | Facebook App Secret|
| `SCHICHTID_FACEBOOK_ENABLED`      | `1` to enable      |

### Social Providers — GitHub

| Variable                          | Description        |
|-----------------------------------|--------------------|
| `SCHICHTID_GITHUB_CLIENT_ID`      | GitHub OAuth App Client ID    |
| `SCHICHTID_GITHUB_CLIENT_SECRET`  | GitHub OAuth App Client Secret|
| `SCHICHTID_GITHUB_ENABLED`        | `1` to enable      |

### Social Providers — Microsoft

| Variable                            | Default    | Description              |
|-------------------------------------|------------|--------------------------|
| `SCHICHTID_MICROSOFT_CLIENT_ID`     | —          | Azure App Client ID      |
| `SCHICHTID_MICROSOFT_TENANT_ID`     | `common`   | Azure tenant (or `organizations`, `consumers`, specific tenant UUID) |
| `SCHICHTID_MICROSOFT_CLIENT_SECRET` | —          | Azure App Client Secret  |
| `SCHICHTID_MICROSOFT_ENABLED`       | `0`        | `1` to enable            |

### Social Providers — Discord, LinkedIn, Twitter/X, Slack

| Variable                            | Description                 |
|-------------------------------------|-----------------------------|
| `SCHICHTID_DISCORD_CLIENT_ID`       | Discord Application Client ID    |
| `SCHICHTID_DISCORD_CLIENT_SECRET`   | Discord Application Client Secret|
| `SCHICHTID_DISCORD_ENABLED`         | `1` to enable               |
| `SCHICHTID_LINKEDIN_CLIENT_ID`      | LinkedIn App Client ID      |
| `SCHICHTID_LINKEDIN_CLIENT_SECRET`  | LinkedIn App Client Secret  |
| `SCHICHTID_LINKEDIN_ENABLED`        | `1` to enable               |
| `SCHICHTID_TWITTER_CLIENT_ID`       | Twitter/X OAuth 2.0 Client ID    |
| `SCHICHTID_TWITTER_CLIENT_SECRET`   | Twitter/X OAuth 2.0 Secret  |
| `SCHICHTID_TWITTER_ENABLED`         | `1` to enable               |
| `SCHICHTID_SLACK_CLIENT_ID`         | Slack App Client ID         |
| `SCHICHTID_SLACK_CLIENT_SECRET`     | Slack App Client Secret     |
| `SCHICHTID_SLACK_ENABLED`           | `1` to enable               |

### Login UI Branding

| Variable                            | Default         | Description                     |
|-------------------------------------|-----------------|---------------------------------|
| `SCHICHTID_LOGIN_BRAND_NAME`        | `SchichtID`     | Displayed name on login page    |
| `SCHICHTID_LOGIN_BRAND_LOGO_URL`    | —               | Logo image URL (optional)       |
| `SCHICHTID_LOGIN_BRAND_PRIMARY_COLOR` | `#6366f1`     | Primary button/accent color     |
| `SCHICHTID_LOGIN_BRAND_DARK_MODE`   | `1`             | Enable dark mode by default     |

### Security

| Variable                       | Default | Description                            |
|--------------------------------|---------|----------------------------------------|
| `SCHICHTID_CSRF_ENABLED`       | `1`     | Enable CSRF tokens on login forms      |
| `SCHICHTID_CSRF_SECRET`        | *(required)* | CSRF HMAC secret                 |
| `SCHICHTID_TRUSTED_PROXIES`    | —       | Comma-separated trusted proxy IPs      |
| `SCHICHTID_IP_ALLOWLIST`       | —       | Comma-separated IP allowlist (CIDR OK) |
| `SCHICHTID_IP_DENYLIST`        | —       | Comma-separated IP denylist            |

### Redis (optional session cache)

| Variable                  | Default     | Description              |
|---------------------------|-------------|--------------------------|
| `SCHICHTID_REDIS_ENABLED` | `0`         | Enable Redis session cache|
| `SCHICHTID_REDIS_HOST`    | `127.0.0.1` | Redis host               |
| `SCHICHTID_REDIS_PORT`    | `6379`      | Redis port               |
| `SCHICHTID_REDIS_PASSWORD`| —           | Redis AUTH password      |

### Admin & Localization

| Variable                       | Default              | Description                    |
|--------------------------------|----------------------|--------------------------------|
| `SCHICHTID_ADMIN_API_KEY`      | *(required)*         | Admin API bearer token         |
| `SCHICHTID_DEFAULT_LOCALE`     | `en`                 | Default user locale            |
| `SCHICHTID_SUPPORTED_LOCALES`  | `en,de,fr,es,ar`     | Comma-separated locale list    |

---

## API Reference

### auth_service (port 18081)

#### Health Check
```bash
curl http://localhost:18081/health
# → {"status":"ok","service":"auth_service"}
```

#### Start Email OTP
```bash
curl -X POST http://localhost:18081/v1/auth/challenge \
  -H "Content-Type: application/json" \
  -d '{"email":"user@example.com"}'
# → {"challenge_id":"abc123","expires_in":300}
```

#### Verify Email OTP
```bash
curl -X POST http://localhost:18081/v1/auth/verify \
  -H "Content-Type: application/json" \
  -d '{"challenge_id":"abc123","otp":"482910"}'
# → {"token":"eyJ...","user_id":"uuid","session_id":"..."}
```

#### Start WhatsApp OTP
```bash
curl -X POST http://localhost:18081/v1/auth/whatsapp/challenge \
  -H "Content-Type: application/json" \
  -d '{"phone":"+491234567890"}'
# → {"challenge_id":"xyz789","expires_in":300}
```

#### Verify WhatsApp OTP
```bash
curl -X POST http://localhost:18081/v1/auth/whatsapp/verify \
  -H "Content-Type: application/json" \
  -d '{"challenge_id":"xyz789","otp":"193847"}'
# → {"token":"eyJ...","user_id":"uuid","session_id":"..."}
```

#### Link Social Account
```bash
curl -X POST http://localhost:18081/v1/auth/social/link \
  -H "Content-Type: application/json" \
  -d '{
    "provider": "google",
    "provider_user_id": "1234567890",
    "email": "user@example.com",
    "display_name": "John Doe",
    "picture_url": "https://..."
  }'
# → {"token":"eyJ...","user_id":"uuid","session_id":"..."}
```

#### Get Enabled Social Providers
```bash
curl http://localhost:18081/v1/auth/social/providers
# → {"providers":["google","github","discord"]}
```

#### Refresh Session
```bash
curl -X POST http://localhost:18081/v1/auth/refresh \
  -H "Cookie: schichtid_session=<session_token>"
# → {"token":"eyJ...","expires_in":3600}
```

#### Logout
```bash
curl -X POST http://localhost:18081/v1/auth/logout \
  -H "Cookie: schichtid_session=<session_token>"
# → {"status":"logged_out"}
```

---

### oauth_service (port 18084)

#### OIDC Discovery
```bash
curl http://localhost:18084/.well-known/openid-configuration
```

#### JWKS
```bash
curl http://localhost:18084/.well-known/jwks.json
```

#### Authorization Endpoint
```
GET /oauth/authorize
  ?response_type=code
  &client_id=<client_id>
  &redirect_uri=<uri>
  &scope=openid+email+profile
  &state=<random>
  &code_challenge=<S256_challenge>
  &code_challenge_method=S256
```

#### Token Exchange
```bash
curl -X POST http://localhost:18084/oauth/token \
  -d "grant_type=authorization_code" \
  -d "code=<auth_code>" \
  -d "redirect_uri=<uri>" \
  -d "client_id=<client_id>" \
  -d "code_verifier=<pkce_verifier>"
# → {"access_token":"eyJ...","token_type":"Bearer","expires_in":3600,"id_token":"eyJ..."}
```

#### Token Introspection
```bash
curl -X POST http://localhost:18084/oauth/introspect \
  -u "client_id:client_secret" \
  -d "token=<access_token>"
# → {"active":true,"sub":"uuid","scope":"openid email","exp":...}
```

#### Token Revocation
```bash
curl -X POST http://localhost:18084/oauth/revoke \
  -u "client_id:client_secret" \
  -d "token=<token>"
# → HTTP 200 (empty body)
```

---

### identity_service (port 18082)

#### Get Profile
```bash
curl http://localhost:18082/v1/identity/me \
  -H "Authorization: Bearer <token>"
# → {"user_id":"uuid","email":"...","display_name":"...","avatar_url":"...","locale":"en"}
```

#### Update Profile
```bash
curl -X PATCH http://localhost:18082/v1/identity/me \
  -H "Authorization: Bearer <token>" \
  -H "Content-Type: application/json" \
  -d '{"display_name":"Jane Doe","locale":"de"}'
```

---

### totp_service (port 18083)

#### Enroll TOTP
```bash
curl -X POST http://localhost:18083/v1/totp/enroll \
  -H "Authorization: Bearer <token>"
# → {"secret":"BASE32SECRET","qr_uri":"otpauth://...","backup_codes":["...","..."]}
```

#### Verify TOTP Code
```bash
curl -X POST http://localhost:18083/v1/totp/verify \
  -H "Authorization: Bearer <token>" \
  -H "Content-Type: application/json" \
  -d '{"code":"123456"}'
# → {"valid":true}
```

---

### keys_service (port 18085)

#### Get JWKS
```bash
curl http://localhost:18085/v1/keys/jwks
# → {"keys":[{"kty":"OKP","crv":"Ed25519","use":"sig","kid":"...","x":"..."}]}
```

#### Rotate Keys
```bash
curl -X POST http://localhost:18085/v1/keys/rotate \
  -H "Authorization: Bearer <admin_token>"
# → {"new_kid":"...","old_kid":"...","rotated_at":"..."}
```

---

### login_service (port 18088)

#### Login Page (HTML)
```bash
curl http://localhost:18088/login
# → HTML login page with OTP form + social buttons
```

#### Start OTP via Login UI
```bash
curl -X POST http://localhost:18088/login/start \
  -H "Content-Type: application/json" \
  -d '{"email":"user@example.com"}'
# → {"challenge_id":"...","expires_in":300}
```

#### Social Login Redirect
```
GET /login/social/google   → 302 to Google OAuth
GET /login/social/github   → 302 to GitHub OAuth
GET /login/social/discord  → 302 to Discord OAuth
```

#### Consent Page (HTML)
```
GET /consent?consent_challenge=<id>
```

#### Approve / Deny Consent
```bash
curl -X POST http://localhost:18088/consent/approve \
  -d "consent_challenge=<id>&scopes=openid,email"

curl -X POST http://localhost:18088/consent/deny \
  -d "consent_challenge=<id>"
```

---

## CLI Reference

The `schichtid` CLI provides an interactive REPL and one-shot command execution.

```bash
# Interactive mode
./build/schichtid --env schichtid.prod.env

# One-shot mode
./build/schichtid --env schichtid.prod.env health
```

### Global Flags

| Flag          | Description                            |
|---------------|----------------------------------------|
| `--env <file>`| Load environment from file (default: `schichtid.prod.env`) |
| `--help`      | Show help                              |
| `--version`   | Show version                           |

---

### Command Groups

#### System

| Command         | Description                                         |
|-----------------|-----------------------------------------------------|
| `help`          | Show all commands with descriptions                 |
| `version`       | Show CLI version                                    |
| `exit` / `quit` | Exit the REPL                                       |

#### Services & Health

| Command             | Description                                         |
|---------------------|-----------------------------------------------------|
| `health`            | Check health of all running services (HTTP probe)   |
| `health <service>`  | Check health of a single service                    |
| `status`            | Show Docker container state + HTTP probe for all services |
| `status <service>`  | Show status for a single service                    |
| `start`             | `docker compose up -d` (start all services)         |
| `stop`              | `docker compose down` (stop all services)           |
| `restart`           | `docker compose restart` (restart all services)     |
| `restart <svc>`     | Restart a single service container                  |
| `logs <service>`    | Tail logs for a service (`ctrl+c` to stop)          |
| `ps`                | List all running SchichtID containers               |

#### Environment

| Command       | Description                                           |
|---------------|-------------------------------------------------------|
| `env:show`    | Display all SCHICHTID_* variables from loaded env     |
| `env:check`   | Validate required variables are set and non-empty     |
| `env:reload`  | Re-read env file without restarting REPL              |
| `config:show` | Print all resolved config values (with source)        |

#### Database

| Command             | Description                                          |
|---------------------|------------------------------------------------------|
| `db:ping`           | Test database connectivity                           |
| `db:stats`          | Show table sizes, row counts, index usage            |
| `db:migrate`        | Apply all pending SQL migrations                     |
| `db:migrate:status` | Show which migrations have been applied              |
| `db:shell`          | Open `psql` shell against the SchichtID database     |
| `db:tables`         | List all tables                                      |
| `db:size`           | Show total database size                             |
| `db:connections`    | Show active database connections                     |
| `db:vacuum`         | Run VACUUM ANALYZE                                   |
| `db:backup`         | Dump database to timestamped file                    |
| `db:restore <file>` | Restore database from dump file                      |

#### Users

| Command                          | Description                                     |
|----------------------------------|-------------------------------------------------|
| `users:list`                     | List all users (paginated)                      |
| `users:get <uid_or_email>`       | Show full user record                           |
| `users:create <email>`           | Create a new user interactively                 |
| `users:delete <uid>`             | Delete a user and all associated data           |
| `users:search <query>`           | Search users by email or name                   |
| `users:lock <uid>`               | Lock a user account (block login)               |
| `users:unlock <uid>`             | Unlock a user account                           |
| `users:totp-disable <uid>`       | Remove TOTP from a user (admin reset)           |
| `users:sessions <uid>`           | List active sessions for user                   |
| `users:sessions:revoke <uid>`    | Revoke all sessions for user                    |

#### Sessions

| Command                     | Description                                        |
|-----------------------------|----------------------------------------------------|
| `sessions:list`             | List all active sessions (paginated, newest first) |
| `sessions:get <sid>`        | Show session details                               |
| `sessions:revoke <sid>`     | Revoke a single session                            |
| `sessions:purge`            | Purge all expired sessions from the database       |

#### OAuth Clients

| Command                          | Description                                     |
|----------------------------------|-------------------------------------------------|
| `clients:list`                   | List all registered OAuth clients               |
| `clients:get <client_id>`        | Show client details and allowed scopes          |
| `oauth:create-client <name>`     | Guided interactive client creation wizard       |
| `clients:delete <client_id>`     | Delete an OAuth client                          |
| `clients:rotate-secret <id>`     | Rotate the client secret (generates new secret) |
| `clients:add-scope <id> <scope>` | Add a scope to a client                         |
| `clients:del-scope <id> <scope>` | Remove a scope from a client                    |

#### Scopes

| Command                  | Description                                          |
|--------------------------|------------------------------------------------------|
| `scopes:list`            | List all registered OAuth scopes                     |
| `scopes:create <name>`   | Create a new scope with description                  |
| `scopes:delete <name>`   | Delete a scope (warns if in use)                     |

#### Signing Keys

| Command              | Description                                           |
|----------------------|-------------------------------------------------------|
| `keys:list`          | List all signing keys (kid, algorithm, active/expired)|
| `keys:active`        | Show the currently active signing key                 |
| `keys:rotate`        | Trigger key rotation (calls keys_service /rotate)     |
| `keys:delete <kid>`  | Delete an old signing key (warns if still active)     |
| `keys:jwks`          | Print current JWKS JSON                               |

#### Audit Log

| Command                           | Description                                  |
|-----------------------------------|----------------------------------------------|
| `audit:list`                      | List recent audit events (last 50)           |
| `audit:get <event_id>`            | Show single audit event                      |
| `audit:user <uid>`                | Show all audit events for a user             |
| `audit:search <query>`            | Search audit log by event type or metadata   |
| `audit:purge <days>`              | Delete audit events older than N days        |

#### Social Accounts

| Command                              | Description                                       |
|--------------------------------------|---------------------------------------------------|
| `social:list <uid>`                  | List linked social accounts for a user            |
| `social:user <provider> <prov_uid>`  | Look up SchichtID user by social provider UID     |
| `social:unlink <uid> <provider>`     | Unlink a social account from a user               |

#### OTP / Challenges

| Command                  | Description                                          |
|--------------------------|------------------------------------------------------|
| `challenges:list`        | List active OTP challenges (not yet verified)        |
| `challenges:purge`       | Purge expired challenges from the database           |
| `otp:send <email>`       | Manually send an OTP to an email address (test)      |

#### TOTP / MFA

| Command                  | Description                                          |
|--------------------------|------------------------------------------------------|
| `totp:list`              | List users with TOTP enabled                         |
| `totp:status <uid>`      | Show TOTP enrollment status for a user               |
| `totp:disable <uid>`     | Disable TOTP for a user (admin bypass)               |
| `totp:backup-codes <uid>`| Regenerate backup codes for a user                   |

#### Login Service

| Command                  | Description                                          |
|--------------------------|------------------------------------------------------|
| `logins:list`            | List recent login events (successful + failed)       |
| `logins:user <uid>`      | Show login history for a specific user               |
| `logins:failed`          | Show failed login attempts (last 100)                |
| `logins:stats`           | Show login statistics (counts by provider, period)   |

---

## Social Provider Setup

### Google

1. Go to [Google Cloud Console](https://console.cloud.google.com/) → APIs & Services → Credentials
2. Create an **OAuth 2.0 Client ID** (type: Web application)
3. Add authorized redirect URI: `https://your-domain/login/social/google/callback`
4. Copy Client ID and Client Secret to `schichtid.prod.env`:
   ```
   SCHICHTID_GOOGLE_CLIENT_ID=your-client-id.apps.googleusercontent.com
   SCHICHTID_GOOGLE_CLIENT_SECRET=GOCSPX-your-secret
   SCHICHTID_GOOGLE_ENABLED=1
   ```

### Apple Sign In

1. Go to [Apple Developer](https://developer.apple.com/) → Certificates, IDs & Profiles → Identifiers
2. Register a **Services ID** (e.g. `com.company.app.signin`) — this is your `CLIENT_ID`
3. Enable "Sign In with Apple" and configure your domain + return URLs
4. Under **Keys**, create a new key with "Sign In with Apple" enabled — download the `.p8` file
5. Note your Team ID (top right) and Key ID
6. Place the `.p8` file on the server (e.g. `/opt/schichtid/keys/apple.p8`)
7. Set in `schichtid.prod.env`:
   ```
   SCHICHTID_APPLE_CLIENT_ID=com.company.app.signin
   SCHICHTID_APPLE_TEAM_ID=ABCDE12345
   SCHICHTID_APPLE_KEY_ID=XYZKEY1234
   SCHICHTID_APPLE_PRIVATE_KEY_PATH=/opt/schichtid/keys/apple.p8
   SCHICHTID_APPLE_ENABLED=1
   ```

> Apple Sign In uses a special flow: the client_secret is a short-lived ES256 JWT signed with your P8 key. SchichtID generates this automatically on every token exchange.

### Facebook

1. Go to [Meta for Developers](https://developers.facebook.com/) → My Apps → Create App (type: Consumer)
2. Add "Facebook Login" product
3. Under Settings → Basic, note the App ID and App Secret
4. In Facebook Login → Settings, add Valid OAuth Redirect URIs: `https://your-domain/login/social/facebook/callback`
5. Set in `schichtid.prod.env`:
   ```
   SCHICHTID_FACEBOOK_APP_ID=your-app-id
   SCHICHTID_FACEBOOK_APP_SECRET=your-app-secret
   SCHICHTID_FACEBOOK_ENABLED=1
   ```

### GitHub

1. Go to [GitHub Developer Settings](https://github.com/settings/developers) → OAuth Apps → New OAuth App
2. Set Authorization callback URL: `https://your-domain/login/social/github/callback`
3. Set in `schichtid.prod.env`:
   ```
   SCHICHTID_GITHUB_CLIENT_ID=your-client-id
   SCHICHTID_GITHUB_CLIENT_SECRET=your-client-secret
   SCHICHTID_GITHUB_ENABLED=1
   ```

### Microsoft / Azure AD

1. Go to [Azure Portal](https://portal.azure.com/) → Azure Active Directory → App registrations → New registration
2. Under Authentication, add redirect URI: `https://your-domain/login/social/microsoft/callback`
3. Under Certificates & secrets, create a new client secret
4. Use `SCHICHTID_MICROSOFT_TENANT_ID=common` for multi-tenant, or your specific tenant UUID for single-tenant
5. Set in `schichtid.prod.env`:
   ```
   SCHICHTID_MICROSOFT_CLIENT_ID=your-application-id
   SCHICHTID_MICROSOFT_TENANT_ID=common
   SCHICHTID_MICROSOFT_CLIENT_SECRET=your-secret
   SCHICHTID_MICROSOFT_ENABLED=1
   ```

### Discord

1. Go to [Discord Developer Portal](https://discord.com/developers/applications) → New Application
2. Under OAuth2, add redirect: `https://your-domain/login/social/discord/callback`
3. Set in `schichtid.prod.env`:
   ```
   SCHICHTID_DISCORD_CLIENT_ID=your-client-id
   SCHICHTID_DISCORD_CLIENT_SECRET=your-client-secret
   SCHICHTID_DISCORD_ENABLED=1
   ```

### LinkedIn

1. Go to [LinkedIn Developer Portal](https://www.linkedin.com/developers/apps/new) → Create App
2. Under Auth, add redirect URL: `https://your-domain/login/social/linkedin/callback`
3. Request `openid`, `profile`, `email` scopes
4. Set in `schichtid.prod.env`:
   ```
   SCHICHTID_LINKEDIN_CLIENT_ID=your-client-id
   SCHICHTID_LINKEDIN_CLIENT_SECRET=your-client-secret
   SCHICHTID_LINKEDIN_ENABLED=1
   ```

### Twitter/X

1. Go to [Twitter Developer Portal](https://developer.twitter.com/) → Projects & Apps → New App
2. Enable OAuth 2.0. Set callback URL: `https://your-domain/login/social/twitter/callback`
3. Twitter requires PKCE — SchichtID handles this automatically (code_challenge S256)
4. Set in `schichtid.prod.env`:
   ```
   SCHICHTID_TWITTER_CLIENT_ID=your-client-id
   SCHICHTID_TWITTER_CLIENT_SECRET=your-client-secret
   SCHICHTID_TWITTER_ENABLED=1
   ```

### WhatsApp (Meta Cloud API)

1. Go to [Meta for Developers](https://developers.facebook.com/) → Create App → Business
2. Add the WhatsApp product
3. In WhatsApp → API Setup, note your **Phone Number ID** and **WhatsApp Business Account ID**
4. Create a **System User** in Business Settings with admin permissions
5. Generate a **Permanent Token** for the system user (select `whatsapp_business_messaging` permission)
6. Under Message Templates, create a template named `schichtid_otp` with one variable `{{1}}` for the OTP code — submit for review
7. Set in `schichtid.prod.env`:
   ```
   SCHICHTID_META_WHATSAPP_TOKEN=your-permanent-system-user-token
   SCHICHTID_META_WHATSAPP_PHONE_ID=your-phone-number-id
   SCHICHTID_META_WHATSAPP_BUSINESS_ID=your-business-account-id
   SCHICHTID_META_WHATSAPP_OTP_TEMPLATE=schichtid_otp
   SCHICHTID_META_WHATSAPP_API_VERSION=v19.0
   SCHICHTID_WHATSAPP_ENABLED=1
   ```

---

## Security Model

### Token Types

| Token         | Algorithm | TTL       | Storage             | Purpose                         |
|---------------|-----------|-----------|---------------------|---------------------------------|
| Access JWT    | HS256     | 1 hour    | Memory / HTTP header| API authorization               |
| Session token | SHA-256   | 24 hours  | HttpOnly cookie     | Browser session                 |
| ID Token      | HS256     | 1 hour    | Memory              | OIDC user identity claim        |
| OTP           | CSPRNG    | 5 minutes | PostgreSQL          | One-time passwordless login     |
| Auth code     | CSPRNG    | 10 min    | PostgreSQL          | OAuth authorization code        |
| Refresh token | SHA-256   | 30 days   | PostgreSQL          | Token renewal                   |

### PKCE Enforcement

All public OAuth clients (those without a client_secret, e.g. mobile apps) are required to use PKCE with `code_challenge_method=S256`. The code verifier is hashed with SHA-256 via OpenSSL EVP and compared against the stored challenge at token exchange time.

### Session Security

- Session tokens are 32 random bytes encoded as hex (256 bits of entropy)
- Sessions are stored in PostgreSQL with `user_id`, `created_at`, `last_seen_at`, `ip`, `user_agent`
- `HttpOnly` and `Secure` flags are set on session cookies
- `SameSite=Lax` to prevent CSRF on cross-origin navigation
- Sessions can be revoked individually or all-at-once via API or CLI

### OTP Rate Limiting

- Maximum 3 OTP requests per email/phone per 10-minute window
- OTPs expire after 5 minutes
- Used OTPs are marked consumed and cannot be reused (prevents replay)

### CSRF Protection

- Login forms include a hidden CSRF token (32 random bytes, HMAC-signed with `SCHICHTID_CSRF_SECRET`)
- CSRF tokens are single-use (consumed on POST)
- Social OAuth state parameter is also CSRF-protected using `social_link_states` table

---

## Database Schema Overview

### Core Tables

| Table                  | Description                                 |
|------------------------|---------------------------------------------|
| `users`                | User accounts (id, email, phone, verified)  |
| `otp_challenges`       | Pending email OTP challenges                |
| `sessions`             | Active user sessions                        |
| `totp_secrets`         | TOTP enrollment per user                    |
| `totp_backup_codes`    | One-time recovery codes                     |
| `oauth_clients`        | Registered OAuth 2.0 clients                |
| `oauth_scopes`         | Available OAuth scopes                      |
| `oauth_auth_codes`     | Pending authorization codes                 |
| `oauth_tokens`         | Issued access + refresh tokens              |
| `signing_keys`         | Ed25519 / RSA signing keys with rotation    |
| `audit_events`         | Immutable audit log of all auth events      |
| `external_accounts`    | Linked social provider accounts             |
| `whatsapp_otp_sessions`| WhatsApp OTP challenges via Meta API        |
| `social_link_states`   | CSRF state for OAuth flows (10 min TTL)     |
| `social_login_events`  | Audit log for social login events           |

---

## Contributing

### Project Structure

```
schichtid/
├── src/
│   ├── cli/
│   │   └── cli.cpp                    # Interactive CLI (110+ commands)
│   ├── includes/
│   │   ├── libs/
│   │   │   └── crow_all.h             # Crow HTTP framework (header-only)
│   │   ├── wsDbConfig/
│   │   │   └── db.cpp / db.h          # PostgreSQL connection pool
│   │   └── jwt/                       # jwt-cpp (header-only)
│   └── modules/
│       ├── Auth/
│       │   ├── main.cpp
│       │   ├── config.h               # AuthConfig struct
│       │   ├── routes.h               # All HTTP route registrations
│       │   └── services/
│       │       └── auth_service.h     # OTP, session, social link, WhatsApp
│       ├── identity/
│       ├── TOTP/
│       ├── oauth/
│       ├── keys/
│       ├── audit/
│       ├── mail/
│       │   ├── main.cpp
│       │   └── smtp_sender.cpp / .h
│       └── login/
│           ├── main.cpp
│           ├── config.h               # LoginConfig struct
│           ├── routes.h               # Crow route registrations
│           ├── pages.h                # Embedded HTML/CSS/JS templates
│           └── services/
│               ├── login_service.h    # CSRF state, social flow orchestration
│               └── social_providers.h # Per-provider OAuth implementation
├── sql/
│   └── init/
│       ├── 001_init.sql               # Core tables
│       ├── 002_extensions.sql         # PostgreSQL extensions
│       └── 003_social_accounts.sql    # Social + WhatsApp tables
├── CMakeLists.txt
├── docker-compose.yml
├── schichtid.prod.env                 # Configuration (gitignored)
└── Dockerfile
```

### Adding a New Social Provider

1. Add provider config fields to [src/modules/login/config.h](src/modules/login/config.h):
   ```cpp
   std::string newprovider_client_id{""};
   std::string newprovider_client_secret{""};
   bool newprovider_enabled{false};
   ```

2. Add `fromEnvOrDefaults()` reads in the same file.

3. Add a provider struct in [src/modules/login/services/social_providers.h](src/modules/login/services/social_providers.h):
   ```cpp
   struct NewProvider : public OAuthProvider {
       std::string build_auth_url(const LoginConfig& cfg, const std::string& state) const override;
       SocialProfile exchange_code(const LoginConfig& cfg, const std::string& code,
                                   const std::string& redirect_uri) const override;
   };
   ```

4. Register in `make_provider()` and `ALL_PROVIDERS`.

5. Add env vars to `schichtid.prod.env`.

6. Add SVG icon to the `login_page()` function in [src/modules/login/pages.h](src/modules/login/pages.h).

### Code Style

- C++17, no exceptions in hot paths (use `std::optional` / error structs)
- No RTTI
- Use `nlohmann::json` for all JSON (already included via crow)
- Use `libcurl` for all outbound HTTP (synchronous, no async needed)
- All new DB operations go in the service header's methods (not inline in routes)
- Keep routes thin — validate input, call service, return response

### Running Tests

```bash
# Unit tests (if added)
cmake --build build --target test
ctest --test-dir build -V

# Integration test (requires running DB on 5433)
./build/schichtid --env schichtid.prod.env db:ping
./build/schichtid --env schichtid.prod.env health
```

---

## License

MIT License — see [LICENSE](LICENSE) for details.

---

---

## Browser Extension

SchichtID ships a first-party browser extension that turns any browser into a full authentication companion. One codebase supports **Chrome**, **Edge**, and **Firefox**.

```
browser-extension/
├── src/
│   ├── manifest.chrome.json      # Chrome / Edge (Manifest V3)
│   ├── manifest.firefox.json     # Firefox (Manifest V2)
│   ├── background/
│   │   └── service_worker.js     # Session check, badge, context menu, message bus
│   ├── content/
│   │   └── autofill.js           # Form detection, badge injection, OTP autofill
│   ├── popup/
│   │   ├── index.html            # Dark-mode popup UI
│   │   └── popup.js              # Codes | Session | Quick OTP tabs
│   ├── options/
│   │   ├── index.html            # Full settings page
│   │   └── options.js            # Server config, PIN, account management
│   └── lib/
│       ├── totp.js               # RFC 6238 via Web Crypto API (no dependencies)
│       ├── storage.js            # AES-256-GCM encrypted chrome.storage.local
│       └── api.js                # SchichtID HTTP client
└── build.js                      # Builds Chrome + Firefox distributions
```

### Extension Features

| Feature | Description |
|---------|-------------|
| **Live badge** | Green dot = signed in, red = server error, grey = offline |
| **TOTP codes** | All accounts with animated countdown rings in popup |
| **Smart autofill** | Detects email + OTP fields on any page, injects click-to-fill badge |
| **Quick OTP tab** | Send/verify OTP to yourself without leaving the current tab |
| **Session manager** | View current user, refresh or revoke session from popup |
| **Keyboard shortcut** | `Ctrl+Shift+L` to autofill credentials on active tab |
| **Context menu** | Right-click → "Sign in with SchichtID" or "Fill OTP code" |
| **Encrypted vault** | PBKDF2 (100k iterations) + AES-256-GCM, PIN-protected |
| **Import/export** | Encrypted JSON backup/restore |

### Install — Chrome / Edge

```bash
cd browser-extension
npm install
npm run build:chrome

# Chrome: Settings → Extensions → Load unpacked → select dist/chrome/
# Edge:   edge://extensions/ → Load unpacked → select dist/chrome/
```

### Install — Firefox

```bash
npm run build:firefox

# Firefox: about:debugging → This Firefox → Load Temporary Add-on → select dist/firefox/manifest.json
# Firefox Add-ons (permanent): Submit dist/firefox/ zip to addons.mozilla.org
```

### Build for Distribution

```bash
# Build and zip both targets for store submission
npm run package:chrome   # → releases/schichtid-chrome-v1.0.0.zip
npm run package:firefox  # → releases/schichtid-firefox-v1.0.0.zip
```

### Extension Architecture

```
                   Popup (popup.js)
                        │
            ┌───────────┴───────────┐
            │   Background SW       │  ← Session keeper, badge, message bus
            │   (service_worker.js) │
            └───────────┬───────────┘
                        │ chrome.runtime.sendMessage
            ┌───────────┴───────────┐
            │   Content Script      │  ← Form detection, autofill, toasts
            │   (autofill.js)       │
            └───────────────────────┘

   Storage: chrome.storage.local (AES-256-GCM encrypted blobs)
   Crypto:  Web Crypto API (PBKDF2 key derivation, AES-GCM encrypt/decrypt)
   TOTP:    RFC 6238 via Web Crypto HMAC-SHA1 (100% offline)
```

---

## Mobile Authenticator App

SchichtID includes a full-featured **offline-first React Native authenticator** (iOS + Android) built with Expo. TOTP codes are generated entirely on-device — no network required.

```
authenticator-app/
├── app/
│   ├── _layout.tsx           # Root layout — biometric gate, auto-lock
│   ├── unlock.tsx            # PIN + biometric unlock screen
│   └── (tabs)/
│       ├── index.tsx         # TOTP codes + animated countdown rings
│       ├── scan.tsx          # QR code scanner + manual entry
│       └── settings.tsx      # Server URL, security, appearance
├── lib/
│   ├── totp.ts               # RFC 6238 TOTP (pure TypeScript, offline)
│   ├── storage.ts            # AES-256-CBC vault via expo-secure-store
│   └── api.ts                # SchichtID HTTP client (online features)
└── package.json
```

### App Features

| Feature | Description |
|---------|-------------|
| **100% offline TOTP** | Codes generated locally using RFC 6238 + CryptoJS. Works in airplane mode. |
| **Animated countdown rings** | SVG arc ring per account, turns orange at 10s, red at 5s |
| **Biometric unlock** | Face ID (iOS) / fingerprint (Android) via `expo-local-authentication` |
| **Encrypted vault** | AES-256-CBC + PBKDF2 key stored in iOS Keychain / Android Keystore |
| **PIN fallback** | Up to 6-digit PIN, locked after 5 wrong attempts |
| **Auto-lock** | Vault locks when app backgrounds (configurable delay: 1/5/15/30 min) |
| **QR code scanner** | Scan any `otpauth://totp/` QR from any service (Google Auth, GitHub, etc.) |
| **Manual entry** | Add accounts by typing secret, issuer, digits, period |
| **Colored avatars** | Deterministic per-issuer color, no icon downloads |
| **Haptic feedback** | Tap feedback on copy, success, error |
| **Import/export** | AES-encrypted JSON backup (separate export PIN) |
| **Push notifications** | SchichtID can push OTP codes via `expo-notifications` (when online) |
| **Dark theme** | Dark-first UI (#0f0f1a base), system theme support |

### Setup & Build

```bash
cd authenticator-app
npm install

# Development (requires Expo Go app on device)
npx expo start

# Run on specific platform
npx expo start --ios
npx expo start --android

# Production builds (requires EAS CLI)
npm install -g eas-cli
eas login
eas build --platform ios      # → .ipa for App Store
eas build --platform android  # → .aab for Google Play
eas build --platform all      # → both simultaneously

# Submit to stores
eas submit --platform ios
eas submit --platform android
```

### Security Model

```
Device (offline)
  ├── TOTP generation: CryptoJS HMAC-SHA1 → RFC 6238 truncation
  ├── Vault key:       PBKDF2(PIN, deviceSalt, 100k rounds, SHA-256)
  ├── Key storage:     expo-secure-store (iOS Keychain / Android Keystore)
  ├── Biometric gate:  OS-level (Face ID / Biometry) on key retrieval
  └── Account data:    AES-256-CBC encrypted blob in Keychain

Network (when online)
  ├── Send/verify OTP:  auth_service /v1/auth/challenge + /verify
  ├── Session refresh:  auth_service /v1/auth/refresh
  └── Push delivery:    expo-notifications ← mail_service webhook
```

### Adding a TOTP Account

1. Open the **Scan** tab
2. Point the camera at any `otpauth://` QR code (from Google Authenticator setup, GitHub, Discord, etc.)
3. Confirm the account details → tap **Add Account**
4. The account appears immediately in the **Codes** tab

Or tap **Enter code manually** and type the Base32 secret.

### Account Compatibility

The app is fully compatible with any service that uses TOTP (RFC 6238):

| Service | Works |
|---------|-------|
| Google | ✅ |
| GitHub | ✅ |
| Discord | ✅ |
| Microsoft | ✅ |
| Twitter/X | ✅ |
| Facebook | ✅ |
| Cloudflare | ✅ |
| AWS IAM | ✅ |
| SchichtID (self-hosted) | ✅ |
| Any standard TOTP | ✅ |

---

## Acknowledgements

- [Crow](https://crowcpp.org/) — C++ microframework for web
- [libpqxx](https://pqxx.org/) — C++ PostgreSQL client
- [jwt-cpp](https://github.com/Thalhammer/jwt-cpp) — JWT header-only library
- [nlohmann/json](https://github.com/nlohmann/json) — JSON for Modern C++
- [OpenSSL](https://www.openssl.org/) — Cryptography (ECDSA, SHA-256, PKCE)
- [libcurl](https://curl.se/libcurl/) — HTTP client (social provider calls, service-to-service)
