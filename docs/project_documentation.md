# Daily Life Forgotten Task Detector (DLFTD)
## Project Documentation

**Degree:** Master of Computer Applications (MCA)
**Implementation language (core):** C11
**Interface:** HTML, CSS, JavaScript served by the C backend
**Storage:** Binary files managed with C file handling

---

## 1. Abstract

People do not usually abandon important chores because they cannot do them. They abandon them
because the task disappears from attention: the electricity bill is remembered at midnight, the
medicine is remembered after breakfast, the assignment is remembered after the deadline. Ordinary
to-do lists treat every task identically and forget the miss as soon as it happens, so the same
task is missed again the following month.

The **Daily Life Forgotten Task Detector (DLFTD)** is a local desktop task workspace that treats
forgetfulness itself as the data to be analysed. Every task carries a miss counter and an
append-only event history. A weighted priority engine combines importance, missed frequency,
urgency and task age into a single 0–100 score. A rule-based pattern engine identifies tasks and
categories that are repeatedly forgotten and converts them into concrete advice. All of this is
implemented in C using structures, manually managed singly linked lists, dynamic memory allocation,
merge sort, binary search, date arithmetic and binary file handling.

The interface is a deliberately restrained productivity dashboard: an off-white canvas, white
surfaces, charcoal typography and a single blue accent. It is served by a small HTTP server
implemented in the same C program, so the browser talks to the real backend rather than to mock data.

---

## 2. Objectives

1. Record daily tasks with title, description, category, due date and time, importance, estimated
   duration and reminder preference.
2. Persist all records across sessions in binary files written and read by C.
3. Detect forgotten tasks by counting misses per task and aggregating them per category over time.
4. Compute a transparent priority score from four normalised components and explain it to the user.
5. Produce rule-based recommendations that reference the user's own stored data.
6. Provide daily, weekly and monthly reports, plus CSV export for offline analysis.
7. Demonstrate core C concepts — structures, pointers, linked lists, dynamic allocation, sorting,
   searching, file handling — in a single coherent application.
8. Deliver a professional, consistent user interface rather than a visual prototype.

---

## 3. Scope

**Included**

- Single local user per installation, optional sign-in with a salted password hash.
- Eight modules: Dashboard, My Tasks, Add New Task, Missed Tasks, Forgotten Patterns,
  Priority Analysis, Reports, Settings.
- Task lifecycle: Pending → Completed / Missed / Rescheduled, with history events.
- Binary persistence with corruption recovery and validation.
- CSV export of tasks, history and missed tasks.

**Deliberately out of scope**

- Multi-user accounts, cloud sync or mobile applications.
- Push notifications or operating-system alarms (the reminder preference is recorded and shown,
  but delivery is left to the user's own calendar).
- Recurring task generation (a future enhancement, see section 15).

---

## 4. System architecture

The system is a three-layer local application. The browser never computes a priority score or a
report; it renders JSON produced by the C program.

```
┌──────────────────────────────────────────────────────────────────────┐
│                         Browser (frontend/)                          │
│   index.html  ·  style.css  ·  script.js                             │
│   views, forms, SVG charts, fetch() calls, session token in storage  │
└───────────────────────────────┬──────────────────────────────────────┘
                                │  HTTP/1.1  (localhost:3000)
                                │  JSON request / response
┌───────────────────────────────▼──────────────────────────────────────┐
│                      C backend (one process)                         │
│                                                                      │
│  ┌────────────┐   ┌───────────────────────────────────────────────┐   │
│  │  http.c    │   │                  main.c                       │   │
│  │ sockets,   │──▶│  router → handlers → JSON serialisation        │   │
│  │ parsing    │   │  dashboard aggregation, validation, static    │   │
│  └────────────┘   └───────┬──────────────┬──────────────┬─────────┘   │
│                           │              │              │             │
│                    ┌──────▼─────┐ ┌──────▼──────┐ ┌─────▼──────┐      │
│                    │ priority.c │ │ forgotten.c │ │ reports.c  │      │
│                    │ score      │ │ patterns +  │ │ series,    │      │
│                    │ formula    │ │ rules       │ │ summaries, │      │
│                    └──────┬─────┘ └──────┬──────┘ │ CSV        │      │
│                           │              │        └─────┬──────┘      │
│                    ┌──────▼──────────────▼──────────────▼─────┐       │
│                    │             task.c                       │       │
│                    │  Task linked list · merge sort · binary   │       │
│                    │  search · History dynamic array            │       │
│                    └──────────────────┬───────────────────────┘       │
│                                       │                               │
│                    ┌──────────────────▼───────────────────────┐       │
│                    │ storage.c  ·  auth.c  ·  util.c  · json.c │       │
│                    │ binary files, hashing, dates, JSON        │       │
│                    └──────────────────┬───────────────────────┘       │
└───────────────────────────────────────┼──────────────────────────────┘
                                        │
                    ┌───────────────────▼───────────────────┐
                    │  data/tasks.dat  data/history.dat     │
                    │  data/settings.dat  data/users.dat    │
                    │  (binary, versioned headers)          │
                    └───────────────────────────────────────┘
```

### Mermaid version

```mermaid
flowchart TB
    U[User] --> B[Browser: index.html + script.js]
    B -- "JSON over HTTP" --> H[C http.c server]
    H --> R[main.c router and handlers]
    R --> T[task.c linked list]
    R --> P[priority.c scoring]
    R --> F[forgotten.c patterns and rules]
    R --> RP[reports.c analytics and CSV]
    P --> ST[storage.c binary I/O]
    F --> T
    RP --> T
    ST --> D[(tasks.dat / history.dat / settings.dat / users.dat)]
    R --> A[auth.c sessions and hashing]
    A --> ST
```

### Request lifecycle

1. The browser sends `GET /api/dashboard` with the `X-Session-Token` header.
2. `http.c` accepts the socket, parses the request line, headers and body.
3. `main.c` validates the session with `auth.c`, then runs the handler.
4. The handler walks the task list, calls `priority.c` and `forgotten.c`, and writes JSON into a
   growable buffer from `json.c`.
5. `http.c` writes the response headers and body and closes the connection.

---

## 5. Module design

| Module | Responsibility | Key functions |
| --- | --- | --- |
| `task.c` | Task records, linked list, sorting, searching, history array | `task_append`, `task_remove`, `task_sort_array`, `task_binary_search`, `history_add` |
| `priority.c` | Component weights, score, classification | `priority_compute`, `priority_recalculate` |
| `forgotten.c` | Repeated-miss collection, category statistics, trend, rules | `forgotten_collect`, `forgotten_category_stats`, `forgotten_insights` |
| `reports.c` | Daily/weekly series, summary, CSV generation | `reports_series`, `reports_summary`, `reports_csv_tasks` |
| `storage.c` | Binary persistence and recovery | `storage_load`, `storage_save_tasks`, `storage_save_all` |
| `auth.c` | Local account, hashing, sessions | `auth_init`, `auth_login`, `auth_validate` |
| `http.c` | TCP server, HTTP parsing, response writing | `http_listen`, `http_serve_forever` |
| `json.c` | JSON output builder and flat-body reader | `jw_*`, `json_get_string` |
| `util.c` | Dates, string helpers, SHA-256, random tokens | `date_to_days`, `sha256_hex`, `password_hash` |
| `seed.c` | Demonstration dataset | `seed_demo_data` |

Each module has a header file describing its public interface, so the implementation can be
replaced without touching its callers (information hiding).

---

## 6. Data structures

### 6.1 Task — a node of a singly linked list

```c
typedef struct Task {
    int id;
    char title[TITLE_LEN];          /* 128 */
    char description[DESC_LEN];     /* 512 */
    int category;                   /* Category enum      */
    char due_date[DATE_LEN];        /* "YYYY-MM-DD"       */
    char due_time[TIME_LEN];        /* "HH:MM"            */
    int importance;                 /* Importance enum    */
    int duration_min;
    int reminder;                   /* ReminderPref enum  */
    int status;                     /* TaskStatus enum    */
    int times_missed;
    int times_completed;
    char created_on[DATE_LEN];
    char completed_on[DATE_LEN];
    char last_missed_on[DATE_LEN];
    char last_action_on[DATE_LEN];
    int priority;                   /* cached score       */
    struct Task *next;              /* link to next node  */
} Task;
```

The linked list was chosen deliberately over a fixed array: the number of tasks is unknown at
compile time, insertion never requires copying records, and each node is allocated with `calloc`
(which also zeroes the record). Traversal is O(n), which is entirely adequate for a personal task
list, and it lets the project demonstrate pointer manipulation honestly.

Relevant pointer operations:

```c
/* append at the tail: walk to the last node and link */
void task_append(Task **head, Task *node) {
    node->next = NULL;
    if (!*head) { *head = node; return; }
    Task *p = *head;
    while (p->next) p = p->next;
    p->next = node;
}

/* unlink by id, repairing either the head pointer or the previous node */
int task_remove(Task **head, int id) {
    Task *prev = NULL, *cur = *head;
    while (cur) {
        if (cur->id == id) {
            if (prev) prev->next = cur->next;
            else      *head = cur->next;
            free(cur);
            return 1;
        }
        prev = cur;
        cur = cur->next;
    }
    return 0;
}
```

Passing `Task **head` is what allows the function to modify the caller's head pointer — a classic
pointer-to-pointer technique for linked lists.

### 6.2 History — a dynamic array

```c
typedef struct {
    int task_id;
    char title[TITLE_LEN];
    int event;              /* Created / Completed / Missed / Rescheduled / Edited */
    char date[DATE_LEN];
    char time[TIME_LEN];
    int priority;           /* priority at the moment of the event */
} HistoryEvent;

typedef struct {
    HistoryEvent *items;
    int count;
    int cap;
} History;
```

`history_add` grows the array geometrically with `realloc` (32 → 64 → 128 …), giving amortised
O(1) appends. If the allocation fails the old buffer is kept, so no data is lost.

### 6.3 Settings and App

`Settings` holds the display name, role, week start, default reminder, urgent threshold and the
completed-task visibility flag. `App` (in `storage.h`) owns the list head, the history, the
settings, the next free id and the data directory, and is passed to handlers through the HTTP
server's `void *ctx`.

---

## 7. Algorithms

### 7.1 Priority calculation

```
Priority = 0.40 × Importance + 0.30 × MissedFrequency + 0.20 × Urgency + 0.10 × Age
```

Every component is normalised to 0–100, so the result is also 0–100.

**Importance** is a direct lookup:

| Level | Weight |
| --- | --- |
| Low | 25 |
| Medium | 50 |
| High | 75 |
| Critical | 100 |

**Missed frequency** grows quickly at first and then saturates, so a single slip has a modest
effect while chronic forgetting dominates:

```
missed = 100 − 60 / (times_missed + 0.5)        (0 when times_missed = 0)
```

| Misses | 0 | 1 | 2 | 3 | 4 | 5 | 10 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Weight | 0 | 40 | 60 | 75 | 83 | 87 | 93 |

**Urgency** depends on the days remaining until the due date:

| Situation | Weight |
| --- | --- |
| Overdue | 100 |
| Due today | 96 |
| 1–7 days away | 96 − 8 × days (88 … 40) |
| 8–30 days away | 36 − (days − 8) (36 … 14) |
| 31+ days away | 12 |
| Completed | 0 |

**Age** measures how long a task has remained unresolved: 10 points per day since creation while the
task is not completed, capped at 100 (ten days). Completed tasks contribute 0.

#### Worked example

A task with **High** importance, **missed 3 times**, **due today**, **created today**:

```
importance = 75
missed     = 100 − 60 / 3.5 = 82.86 → 83
urgency    = 96
age        = 0

score = 0.40×75 + 0.30×83 + 0.20×96 + 0.10×0
      = 30.0 + 24.9 + 19.2 + 0.0
      = 74.1 → 74  (band: High)
```

This exact case is asserted by `./dfltd --selftest`.

Second example from the sample data — *Pay electricity bill*: High importance (75), missed 4 times
(87), overdue (100), created 21 days ago (100).

```
score = 30.0 + 26.1 + 20.0 + 10.0 = 86.1 → 86 (band: Critical)
```

#### Classification

| Score | Class |
| --- | --- |
| 80–100 | Critical |
| 60–79 | High |
| 40–59 | Medium |
| 0–39 | Low |

Scores are recalculated after every mutation (`priority_recalculate`) and also when the dataset is
loaded, so time-dependent components such as urgency and age are always current.

### 7.2 Forgotten-pattern detection

```
for each event "mark as missed":
    task.times_missed += 1
    task.status = MISSED
    task.last_missed_on = today
    history.append(MISSED, today, priority)
```

Analysis then works on the tasks and the event log:

1. **Repeated tasks** — every task with `times_missed ≥ 2` is a repeated-miss candidate and is
   ordered by miss count, then priority (`forgotten_collect`).
2. **Category aggregation** — misses, task counts, repeated counts and open counts per category
   (`forgotten_category_stats`). The category with the largest miss total is the "worst category".
3. **Trend** — the number of `MISSED` events in each of the last four seven-day windows
   (`forgotten_trend`).
4. **Comparison week over week** — completed and missed counts for the current and previous week,
   used to state whether productivity improved.
5. **Recommendation text** — the rules below.

### 7.3 Recommendation rules

| Condition | Recommendation |
| --- | --- |
| Missed ≥ 4 times | Break into a smaller step, reminder two days early |
| Missed = 3 | Set an earlier reminder or move to a quieter day |
| Missed = 2 | Pair it with an existing daily routine |
| Missed = 1 and importance ≥ High | Confirm the reminder before the due time |
| Missed = 1 otherwise | Add a one-day reminder |
| Overdue and pending | Reschedule to a realistic date today |
| High importance due within two days | Reserve time now |
| Category with highest miss total | "Your <category> tasks have the highest missed frequency" |
| Overdue tasks exist | Name and recommend the highest-priority overdue task |
| Misses fell week over week | Positive reinforcement with both numbers |
| A category has no misses | Acknowledge it as under control |

Every sentence is produced from stored numbers; there is no random or canned sample text.

### 7.4 Merge sort over an array of task pointers

Sorting a linked list by relinking nodes is fiddly; the project instead builds an array of
pointers, sorts it with a stable merge sort, and streams the result. The nodes themselves are
never copied or moved.

```
merge_sort(arr, lo, hi):
    if lo >= hi: return
    mid = lo + (hi - lo) / 2
    merge_sort(arr, lo, mid)
    merge_sort(arr, mid + 1, hi)
    merge(arr, lo, mid, hi)

merge(arr, lo, mid, hi):
    i = lo, j = mid + 1, k = lo
    while i <= mid and j <= hi:
        if compare(arr[i], arr[j]) <= 0: tmp[k++] = arr[i++]
        else:                            tmp[k++] = arr[j++]
    copy remaining elements
    copy tmp[lo..hi] back to arr
```

Complexity: **O(n log n)** time in the best, average and worst case; **O(n)** extra space. The sort
is stable, so equal scores keep their due-date order because the comparator uses due date and id as
tie-breakers.

Supported keys: priority (score descending, then due date), due date, creation date, title
(case-insensitive), importance, miss count and id.

### 7.5 Searching

Two searches are demonstrated deliberately:

- **Linear search** — `task_find` walks the list comparing ids. O(n). Used for small lists.
- **Binary search** — `lookup_task` builds an id-sorted snapshot and halves the interval. O(log n)
  after an O(n log n) sort, used when the list has eight or more tasks. This shows the classic
  trade-off between sorting once and scanning repeatedly.

```c
Task *task_binary_search(Task *sorted_ids[], int n, int id) {
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        if (sorted_ids[mid]->id == id) return sorted_ids[mid];
        if (sorted_ids[mid]->id < id) lo = mid + 1;
        else hi = mid - 1;
    }
    return NULL;
}
```

Text search is a case-insensitive substring scan over title and description (`util_icontains`),
applied inside the `/api/tasks` filter loop.

### 7.6 Date arithmetic

Dates are stored as `YYYY-MM-DD` strings for readability but compared and offset through day
numbers using Howard Hinnant's `days_from_civil` / `civil_from_days` algorithms. This avoids the
usual pitfalls of month lengths and leap years.

```c
long date_to_days(const char *date);      /* 2026-12-02 -> 20813 */
void date_from_days(long days, char *out);
int  date_diff(const char *from, const char *to);   /* to − from */
```

`date_is_valid` performs strict validation: length, separators, digit check, month range and the
real number of days in that month (so `2026-02-30` is rejected but `2000-02-29` is accepted).

### 7.7 Storage validation and recovery

1. Open the file; a missing file means "start empty", which is not an error.
2. Read the header and verify the magic, the version and a sane record count.
3. Read each record field by field; if any read fails, the file is truncated or corrupted.
4. On any failure: close the file, rename it to `*.bak`, start from an empty list and set a flag
   that the Settings page and the server banner report.
5. After loading, sanitise every field (terminate strings, reject impossible enums, reset invalid
   dates) so a hand-edited file cannot crash the program.

Writes go to the same path with `fopen("wb")`, and every `fwrite` result is checked; a failure is
reported instead of ignored.

### 7.8 Password hashing

`users.dat` stores a 16-byte random salt and a 64-character hex digest. The digest is computed as

```
h0 = SHA-256(salt | password | salt)
h1 = SHA-256(h0 | salt)
...
h512 = SHA-256(h511 | salt)     ← stored
```

The 513 rounds make offline guessing deliberately expensive. Comparison is constant-time
(`secure_compare` accumulates XOR differences) to avoid leaking information through timing.
Sessions are 64-character random tokens held in memory with a twelve-hour expiry.

---

## 8. File formats

All integers are native `int`; strings are fixed-size NUL-terminated arrays. Writing each field
separately keeps the layout independent of compiler padding.

### tasks.dat

```
offset  field
0       char  magic[8]      "DLFTDTK\0"
8       int   version       1
12      int   count         number of records
16      record 0
        ├─ int  id
        ├─ char title[128]
        ├─ char description[512]
        ├─ int  category
        ├─ char due_date[11]
        ├─ char due_time[6]
        ├─ int  importance
        ├─ int  duration_min
        ├─ int  reminder
        ├─ int  status
        ├─ int  times_missed
        ├─ int  times_completed
        ├─ char created_on[11]
        ├─ char completed_on[11]
        ├─ char last_missed_on[11]
        ├─ char last_action_on[11]
        └─ int  priority
        record 1 ...
```

### history.dat, settings.dat, users.dat

`history.dat` uses magic `DLFTDHS` and stores `task_id`, `title`, `event`, `date`, `time` and
`priority` per record. `settings.dat` (`DLFTDST`) stores the two name strings and the four
preference integers. `users.dat` (`DLFTDUS`) stores username, salt, hash and creation date.

---

## 9. Flowcharts

### 9.1 Application start-up

```mermaid
flowchart TD
    A[main] --> B[parse --port / --data / --seed]
    B --> C[app_init: defaults, empty list]
    C --> D[storage_load: read .dat files]
    D --> E{header valid?}
    E -- no --> F[rename to .bak, start empty]
    E -- yes --> G[link records into the list]
    F --> H[auth_init: load or create account]
    G --> H
    H --> I{--seed?}
    I -- yes --> J[write sample dataset and exit]
    I -- no --> K[http_listen on port]
    K --> L[accept connection]
    L --> M[parse request]
    M --> N{/api/ path?}
    N -- no --> O[serve static file]
    N -- yes --> P{session valid?}
    P -- no --> Q[401 JSON]
    P -- yes --> R[run handler, write JSON]
    O --> S[send response, close]
    Q --> S
    R --> S
    S --> L
```

### 9.2 Marking a task as missed (the core data path)

```
User clicks "Mark as missed"
        │
        ▼
POST /api/tasks/:id/miss
        │
        ▼
lookup_task(id) ── not found ──▶ 404
        │
        ▼
times_missed++, status = MISSED
last_missed_on = today
        │
        ▼
priority_recalculate()  ── missed weight and urgency rise
        │
        ▼
history_add(MISSED, today, priority)
        │
        ▼
storage_save_tasks() + storage_save_history()
        │
        ▼
JSON response: task + message "Total misses: n"
        │
        ▼
Frontend re-renders; dashboard, patterns and reports reflect the new miss
```

### 9.3 Adding a task

```
fill form → client validation
   │ title empty / invalid date / duration out of range → highlight field, stop
   ▼
POST /api/tasks
   │
   ▼
server validation (independent of the browser)
   │ invalid → 400 with a readable message
   ▼
task_new(next_id) → copy fields → append to list
   │
   ▼
history_add(CREATED) → save tasks + history
   │
   ▼
201 Created + task JSON → frontend navigates to My Tasks
```

---

## 10. API design

The API is a small JSON/REST surface. Responses are built with a growable writer that escapes
strings and inserts commas automatically; requests are read with a flat-object field reader that
skips nested values, so a key of the same name inside a nested object is never mistaken for a
top-level field.

Errors always take the same shape, which lets the frontend show a message without guessing:

```json
{ "error": "Enter a valid due date in YYYY-MM-DD format." }
```

Status codes used: 200, 201, 400 (validation), 401 (session), 404 (missing task or route),
405 (wrong method), 409 (already completed), 413 (oversized body), 500 (allocation or write failure).

---

## 11. User-interface design

- **Canvas and surfaces** — off-white `#f7f8fa` canvas, white cards with 1px `#e6e9ee` borders and a
  very soft shadow; 10–12px radii used sparingly.
- **Typography** — one family (Inter with system fallbacks), 13–14px body, 20px page titles,
  tabular numerals for scores and counts.
- **Accent** — a single blue (`#2563eb`) for primary actions, active navigation and data series;
  red, amber and green appear only as semantic status colours.
- **Density** — 24–28px page padding, 14–18px card padding, 8px control radius, consistent 16px gaps.
- **Charts** — inline SVG bars with grid lines and a legend, drawn from the C-provided series; no
  chart library and no external fonts or CDNs, so the app works fully offline.
- **States** — empty states, loading states, inline field errors, toasts for mutations, a confirm
  dialog for destructive actions and a session-expiry redirect.

Screenshots of every module are in section 13.

---

## 12. Testing

### 12.1 Automated self test

`./dfltd --selftest` prints and asserts:

| Check | Expected | Result |
| --- | --- | --- |
| SHA-256("abc") | `ba7816bf…f20015ad` | pass |
| `date_from_days(date_to_days(d))` for 2026-12-02, 2000-02-29, 1970-01-01 | identical strings | pass |
| Weekday of 2026-12-02 | Wednesday (3) | pass |
| `date_is_valid("2026-02-30")` | 0 | pass |
| Priority of High / 3 misses / due today / new | 74 | pass |

### 12.2 Functional test cases

| # | Test | Expected | Observed |
| --- | --- | --- | --- |
| 1 | Start with no data files | files created, empty list, account created | pass |
| 2 | Log in with `student` / `task123` | session token, dashboard loads | pass |
| 3 | Log in with a wrong password | 401, inline error, no session | pass |
| 4 | Request `/api/tasks` without a token | 401 JSON | pass |
| 5 | Create a task with an empty title | 400 and a field error, no record | pass |
| 6 | Create with `2026-02-30` | rejected as an invalid date | pass |
| 7 | Create a valid task | appears in My Tasks with a computed score | pass |
| 8 | Search "bonafide" | only the matching task, count "1 of 21" | pass |
| 9 | Filter category = Education | only education tasks | pass |
| 10 | Filter status = Completed | only completed tasks | pass |
| 11 | Sort by due date | earliest due date first | pass |
| 12 | Sort by priority | highest score first (94, 92, 87 …) | pass |
| 13 | Mark a task missed | miss count +1, status Missed, history event | pass |
| 14 | Complete a task | status Completed, history event, dashboard total changes | pass |
| 15 | Complete the same task twice | 409 "already completed" | pass |
| 16 | Reschedule a task | new date/time, status Rescheduled | pass |
| 17 | Reports: switch week ↔ month | chart and labels change | pass |
| 18 | Export history CSV | `dfltd-history.csv` downloaded with rows | pass |
| 19 | Notifications bell | panel lists overdue / critical / due-today items | pass |
| 20 | Log out | session invalidated, sign-in screen shown | pass |
| 21 | Restart the server | tasks and history still present (binary persistence) | pass |
| 22 | Corrupt `tasks.dat` header | backup written, app starts empty without crashing | pass |

### 12.3 Recovery test

To verify corruption handling, the first bytes of `tasks.dat` were replaced (`printf 'XXXXXXXX'`),
the server restarted, and the application reported that a backup had been kept while continuing to
run with an empty task list.

---

## 13. Screenshots

| Module | Screen |
| --- | --- |
| Sign in | ![Sign in](screenshots/sign-in.webp) |
| Dashboard | ![Dashboard](screenshots/dashboard.webp) |
| My Tasks | ![My Tasks](screenshots/my-tasks.webp) |
| Task history dialog | ![Task history](screenshots/task-history.webp) |
| Add New Task | ![Add task](screenshots/add-task.webp) |
| Missed Tasks | ![Missed tasks](screenshots/missed-tasks.webp) |
| Forgotten Patterns | ![Patterns](screenshots/forgotten-patterns.webp) |
| Priority Analysis | ![Priority](screenshots/priority-analysis.webp) |
| Reports | ![Reports](screenshots/reports.webp) |
| Settings | ![Settings](screenshots/settings.webp) |

---

## 14. Complexity summary

| Operation | Data structure / algorithm | Complexity |
| --- | --- | --- |
| Append task | linked list tail walk | O(n) |
| Delete task by id | linked list unlink | O(n) |
| Find by id, small list | linear search | O(n) |
| Find by id, large list | sort snapshot + binary search | O(n log n) + O(log n) |
| Sort by any key | merge sort on pointer array | O(n log n), O(n) space |
| Recalculate all scores | single traversal | O(n) |
| Dashboard | filters + sort of focus list | O(n log n) |
| Add history event | dynamic array append (amortised) | O(1) |
| Load / save all tasks | binary I/O | O(n) |
| Weekly report series | one pass over history | O(h) for h events |

---

## 15. Limitations and future scope

**Limitations**

- One local account per installation; no roles or sharing.
- Reminders are recorded preferences, not delivered alarms.
- Reports aggregate the full history in memory; extremely large histories would benefit from paging.
- The HTTP server is single-threaded, which is fine for one local user but not for concurrency.

**Future enhancements**

1. Recurring tasks (daily / weekly) with automatic instance generation.
2. Automatic miss detection at midnight for tasks whose due date passed uncompleted.
3. A "snooze" action that records how often a task is postponed, feeding a procrastination metric.
4. Bayesian or exponential-decay weighting of recent misses instead of a flat counter.
5. Machine-learning categorisation of new tasks from their titles (kept out of scope to preserve
   the pure-C requirement).
6. Multi-user support with per-user task files.
7. Desktop packaging (native window via WebView) and OS-level reminders.

---

## 16. Conclusion

DLFTD shows that a small, carefully structured C program can support a genuinely useful product.
Linked lists model the task set, merge sort and binary search are used where they belong, binary
files with validated headers keep the data alive between sessions, and two compact engines turn
raw records into a priority ranking and actionable advice. The interface stays out of the way: it
renders what the backend computes and sends intent back as JSON.

The result is an application that is honest about its data — every recommendation can be traced to a
miss counter in `tasks.dat` or an event in `history.dat` — and that remains easy to explain in a viva.

---

## 17. References

1. B. W. Kernighan and D. M. Ritchie, *The C Programming Language*, 2nd ed., Prentice Hall, 1988.
2. ISO/IEC 9899:2011, *Programming languages — C*.
3. H. Hinnant, "chrono-Compatible Low-Level Date Algorithms" (civil-from-days algorithms).
4. NIST FIPS 180-4, *Secure Hash Standard (SHS)*, 2015.
5. R. Sedgewick and K. Wayne, *Algorithms*, 4th ed., Addison-Wesley, 2011 (merge sort, binary search).
6. RFC 7230, *Hypertext Transfer Protocol (HTTP/1.1): Message Syntax and Routing*.
