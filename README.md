# MemLab

A memory-management teaching tool for students that visualizes allocation, paging, and page replacement.

## Sprint 2 status

The current release includes the C memory core, REST API, PostgreSQL schema and seed data, JWT authentication, Docker Compose setup, and API documentation.

## Run it locally

```bash
make -C core
cd backend
npm install
npm start
```

PostgreSQL must listen on `localhost:5432` with database `memlab`, user `memlab`, and password `memlab`, or set `DB_HOST`, `DB_PORT`, `DB_NAME`, `DB_USER`, and `DB_PASSWORD`.

For the full stack:

```bash
docker compose up --build
```

## API

- `GET /health`
- `POST /api/auth/register`
- `POST /api/auth/login`
- `POST /api/traces`
- `GET /api/traces`
- `GET /api/traces/:id`

See `openapi.yaml`.

## Core

The C process reads one JSON request from stdin and writes one JSON response to stdout. The backend starts it as a child process with a three-second timeout.

cd "C:\Users\DELL\Desktop\os-team project"
docker compose up --build

http://localhost:3000/health i
