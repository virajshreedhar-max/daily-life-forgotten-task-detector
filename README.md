# Daily Life Forgotten Task Detector (DLFTD)

A desktop-style task workspace whose core is written in **C**. Unlike an ordinary to-do list, DLFTD
records every missed task, detects the activities you forget repeatedly, scores each task with a
documented weighted formula, and turns the stored data into concrete advice.

The user interface is HTML/CSS/JavaScript running in the browser, served by a small C HTTP server
that lives on your machine. Every calculation — priority, pattern detection, reports, CSV export —
happens in the C backend. The browser is only a view.

![Dashboard](docs/screenshots/dashboard.webp)

### Live demo

**<https://dlftd-live-demo-in80sy.freebuff.site>** — sign in with `student` / `task123`.

The demo runs the same interface in the browser with the sample dataset. A small JavaScript
layer (`deploy/demo-api.js`) answers the API calls and saves changes in the browser, because a
static host cannot start the C server. The real application is the C binary described below.

---

## 1. Why this is not a normal to-do list

| Ordinary to-do app | DLFTD |
| --- | --- |
| Shows a flat list | Ranks tasks by a weighted priority score |
| Forgets a miss | Counts misses per task and per category, forever |
| No explanation | Explains the score component by component |
| Generic reminders | Rule-based advice built from the user's own history |
| Data in local storage | Binary records in `tasks.dat` / `history.dat` managed by C |

Key features:

- **Forgotten-pattern engine** — miss counters, category aggregation, four-week trend, repeated-miss detection.
- **Priority engine** — 40% importance, 30% missed frequency, 20% urgency, 10% task age, normalised to 0–100.
- **Rule-based recommendations** — generated from real records, never random text.
- **Full task lifecycle** — pending, completed, missed, rescheduled, with an append-only history log.
- **Reports and CSV export** — daily and weekly completion, category forgetfulness, priority distribution.
- **Local account** — salted, iterated SHA-256 password hash and in-memory session tokens.

---

## 2. Requirements

| Requirement | Notes |
| --- | --- |
| C compiler | `gcc` or `clang` with C11 support |
| `make` | Optional; a one-line `gcc` command is given below |
| POSIX system | Linux, macOS or WSL (the server uses BSD sockets and POSIX file APIs) |
| Browser | Any modern browser (Chrome, Edge, Firefox, Safari) |

No third-party libraries, no Node.js, no Python, no database server.

---

## 3. Build and run

```bash
# 1. compile
make

# 2. load the sample dataset (optional; the app also starts empty)
make seed

# 3. start the local server (defaults to port 8080)
./dfltd --port 3000

# 4. open the application
#    http://localhost:3000
```

Sign in with the locally created demo account:

```
username: student
password: task123
```

The password is never stored in plain text — `users.dat` keeps a random 16-byte salt and a
513-round SHA-256 digest.

Without `make`:

```bash
gcc -std=c11 -O2 -Wall -Wextra -D_POSIX_C_SOURCE=200809L backend/*.c -o dfltd
```

Useful flags:

```bash
./dfltd --port 8080          # port to listen on
./dfltd --data mydata        # alternative data directory
./dfltd --static frontend    # alternative frontend directory
./dfltd --seed               # rewrite the sample dataset and exit
./dfltd --selftest           # verify SHA-256, date arithmetic and the priority formula
./dfltd --help
```

---

## 4. Project structure

```
DLFTD/
├── backend/
│   ├── main.c          API router, dashboard aggregation, static file serving
│   ├── task.c/.h       task records, singly linked list, merge sort, history
│   ├── priority.c/.h   priority score and classification
│   ├── forgotten.c/.h  forgotten-pattern engine and recommendation rules
│   ├── reports.c/.h    report series, summaries and CSV builders
│   ├── storage.c/.h    binary .dat persistence, corruption recovery
│   ├── auth.c/.h       salted password hashing and sessions
│   ├── http.c/.h       minimal HTTP/1.1 server on BSD sockets
│   ├── json.c/.h       JSON writer and flat-object reader
│   ├── util.c/.h       dates, strings, SHA-256, random tokens
│   └── seed.c/.h       sample dataset used for the demonstration
├── frontend/
│   ├── index.html      application shell and sign-in screen
│   ├── style.css       design system and layout
│   └── script.js       views, forms, charts and API calls
├── data/
│   ├── tasks.dat       task records (binary)
│   ├── history.dat     append-only event log (binary)
│   ├── settings.dat    user preferences (binary)
│   └── users.dat       local account with salted hash (binary)
├── docs/
│   ├── project_documentation.md
│   ├── viva_questions.md
│   └── screenshots/
├── Makefile
└── README.md
```

---

## 5. Feature tour

### Dashboard
Total, completed, pending and missed counts, today's schedule, the seven-day productivity chart,
the **Tasks You Often Forget** table with a recommended action, **Today's Focus** (three highest
priority open tasks) and the rule-based recommendation list.

### My Tasks
Search by title or description, filter by category and status, sort by priority, due date, creation
date, miss count or title. Row actions: complete, mark missed, reschedule, view history, edit, delete.

### Add New Task
Title, description, category (Personal, Education, Health, Work, Household, Financial, Other),
due date, due time, importance (Low / Medium / High / Critical), estimated duration and reminder
preference. Client and server both validate; empty titles, invalid dates and invalid times are rejected.

### Missed Tasks
Every task in the Missed state plus every overdue task, with its recommendation and quick actions.

### Forgotten Patterns
Total misses, repeated-task count, worst category, per-task miss table, category bars, four-week
trend and the complete rule-based insight list.

### Priority Analysis
The formula and its weights, average score, critical-band count, per-component breakdown for every
task, and the distribution across the four bands.

### Reports
Last-7-days and last-6-weeks views, completion ring, category-wise forgetfulness, priority
distribution, most-missed table and three CSV exports (tasks, history, missed).

### Settings
Display name, role, week start, default reminder, urgent threshold, completed-task visibility,
data directory and record counts, dataset restore and CSV export.

---

## 6. The two engines

### Priority

```
priority = 0.40 × importance + 0.30 × missed + 0.20 × urgency + 0.10 × age
```

| Component | Range | Rule |
| --- | --- | --- |
| Importance | 25 / 50 / 75 / 100 | Low / Medium / High / Critical |
| Missed frequency | 0–100 | `100 − 60 / (misses + 0.5)`, 0 when never missed |
| Urgency | 0–100 | 100 overdue, 96 due today, −8 per day up to a week, then a slow decay |
| Age | 0–100 | 10 points per day pending, capped at 10 days; 0 when completed |

Bands: **80–100 Critical**, **60–79 High**, **40–59 Medium**, **0–39 Low**.

### Forgotten patterns

1. Every "mark as missed" increments `times_missed`, stores `last_missed_on` and appends a
   `MISSED` event to `history.dat`.
2. Tasks missed twice or more are repeated-miss candidates; the dashboard shows four,
   the pattern page shows all of them ordered by miss count and priority.
3. Category statistics sum misses per category to find the worst area of neglect.
4. The weekly trend counts `MISSED` events in four seven-day windows.
5. Rules turn those numbers into sentences, for example:
   *"You have missed this task three times. Consider scheduling an earlier reminder."*

---

## 7. HTTP API

| Method | Endpoint | Purpose |
| --- | --- | --- |
| GET | `/api/meta` | Categories, importances, statuses, reminders, today |
| POST | `/api/login` | Exchange credentials for a session token |
| GET | `/api/session` | Check the current token |
| POST | `/api/logout` | Invalidate the token |
| GET | `/api/dashboard` | Counts, weekly series, focus, schedule, notifications, insights |
| GET | `/api/tasks?status=&category=&q=&sort=` | Filtered, sorted task list |
| POST | `/api/tasks` | Create a task |
| GET | `/api/tasks/:id` | One task plus its history |
| PUT | `/api/tasks/:id` | Update a task |
| DELETE | `/api/tasks/:id` | Delete a task |
| POST | `/api/tasks/:id/complete` | Mark completed |
| POST | `/api/tasks/:id/miss` | Record a miss |
| POST | `/api/tasks/:id/reschedule` | New date/time |
| POST | `/api/tasks/:id/reopen` | Return to pending |
| GET | `/api/missed` | Missed and overdue tasks |
| GET | `/api/history?taskId=&limit=` | Event log |
| GET | `/api/forgotten` | Pattern analysis |
| GET | `/api/priority` | Scores and distribution |
| GET | `/api/reports?period=week\|month` | Report payload |
| GET | `/api/export?type=tasks\|history\|missed` | CSV download |
| GET/PUT | `/api/settings` | Preferences |
| POST | `/api/data/reset` | Restore the sample dataset |

All endpoints except `meta`, `login` and `session` require the `X-Session-Token` header.
Sessions expire after twelve hours.

---

## 8. Data files

| File | Header magic | Contents |
| --- | --- | --- |
| `tasks.dat` | `DLFTDTK` | One record per task, written field by field |
| `history.dat` | `DLFTDHS` | Created / completed / missed / rescheduled / edited events |
| `settings.dat` | `DLFTDST` | Display name, role, week start, reminder default, threshold |
| `users.dat` | `DLFTDUS` | Username, salt, iterated SHA-256 hash, creation date |

Each file starts with its magic, a version number and a record count. A file that fails validation
is renamed to `*.bak` and rebuilt, so the application never crashes on malformed data.

---

## 9. Verification

```bash
make selftest
```

checks the SHA-256 implementation against the published `"abc"` test vector, round-trips dates
(including a leap day), validates date rejection, and recomputes one priority score by hand.

A manual test pass is documented in `docs/project_documentation.md` (section 12).

---

## 10. Documentation

- [`docs/project_documentation.md`](docs/project_documentation.md) — abstract, architecture,
  data structures, algorithms, file formats, flowcharts, testing and limitations.
- [`docs/viva_questions.md`](docs/viva_questions.md) — MCA viva questions with answers.
- [`docs/screenshots/`](docs/screenshots) — captured screens of every module.

---

## 11. Troubleshooting

| Symptom | Cause and fix |
| --- | --- |
| `Cannot start server: cannot bind port 3000` | Another process uses the port; pass `--port 3001` |
| Login says the session expired | The server restarted; sessions are in memory, sign in again |
| Page loads but no data | Start the C server from the project root so `frontend/` and `data/` resolve |
| `users.dat` deleted | A new demo account is created with `student` / `task123` on the next start |
| Numbers look stale | Run `make seed` (server stopped) to restore the sample dataset |

---

## 12. License and academic use

Written as an MCA academic project. Free to study, modify and extend for coursework.

## 13. Deploying and hosting

The backend is a single C binary that speaks HTTP itself. That means hosting needs a platform
that runs a **long-lived process** — a container or a VPS. It cannot run on static or
serverless hosts (Vercel, Netlify, GitHub Pages, Cloudflare Pages): they either serve files
only or run short-lived functions, and none of them can execute a C socket server.

A static preview of the interface is deployed at
<https://dlftd-live-demo-in80sy.freebuff.site>. It is the frontend plus `deploy/demo-api.js`,
a browser-side copy of the JSON API that works on the sample dataset and keeps edits in
`localStorage`. It shows the interface and the sample numbers, but the real C engines are not
running there. To try the real engines, build and run the binary below.

A `Dockerfile` is included, so any container host works out of the box:

```bash
docker build -t dfltd .
docker run -p 8080:8080 -v dfltd-data:/app/data dfltd
# open http://localhost:8080
```

Notes for a hosted deployment:

- The container honours `PORT`, so hosts that inject a port (Render, Railway, Fly.io, Koyeb) work unchanged.
- `data/` is declared a volume. Attach persistent storage at `/app/data`, otherwise tasks and
  the `users.dat` account reset on every restart/redeploy.
- Sessions are held in memory, so users sign in again after a restart.
- The demo account is created on first run: `student` / `task123`. Change it before exposing
  the app publicly.
