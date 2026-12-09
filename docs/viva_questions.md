# MCA Viva — Questions and Answers
## Daily Life Forgotten Task Detector (DLFTD)

Answers are written the way they should be spoken: short, specific and tied to the code in this
project. File and function names are given so the examiner can ask to see them.

---

## A. C fundamentals

**1. Why did you choose C for the core instead of JavaScript or Python?**
The project is an academic demonstration of C, and C makes the data structures explicit. The task
set is a hand-written singly linked list with `malloc`/`free`, sorting is a merge sort I wrote, and
persistence is `fwrite`/`fread` with a header I validate. Those are the concepts the project is
meant to show. The browser is only a view; it cannot compute a score or read a `.dat` file.

**2. What is the difference between a structure and a union?**
A structure allocates space for every member simultaneously and all members can hold values at the
same time. A union shares one storage area, so only the most recently written member is valid.
`Task` must hold title, dates, counters and status together, so it is a structure. A union would be
appropriate for a variant record where only one interpretation is active.

**3. Why is `struct Task` self-referential?**
It contains `struct Task *next`, a pointer to the same type. A structure cannot contain an instance
of itself (its size would be infinite), but it can contain a pointer to one, which is exactly what a
linked list needs.

**4. What does `Task **head` mean and why is it used?**
It is a pointer to the caller's head pointer. Functions such as `task_append(&app->tasks, t)` and
`task_remove(&head, id)` must be able to change the head itself — for example when removing the
first node. With `Task *head` the function would only modify its local copy.

**5. Where do you use dynamic memory allocation and why?**
`task_new` uses `calloc` for each task node, `history_add` uses `realloc` to grow the history array,
`task_sort_array` allocates a temporary pointer array for merge sort, and the JSON writer grows its
buffer with `realloc`. The number of tasks and events is unknown at compile time, so fixed arrays
would either waste memory or impose an arbitrary limit.

**6. How do you handle allocation failure?**
Every allocation is checked. `task_new` returns `NULL` and the API returns HTTP 500 with a message;
`history_add` keeps the old buffer if `realloc` fails so no data is lost; `task_sort_array` simply
leaves the list unsorted rather than crashing. `json.c` sets a `failed` flag and stops writing.

**7. What is a dangling pointer and how do you avoid it?**
A pointer that still refers to memory that has been freed. In `task_remove` the node is unlinked
first and then freed, and the loop stops immediately, so nothing reads it afterwards. In
`task_list_free` the next pointer is saved before the current node is freed.

**8. What is a memory leak and how did you prevent it?**
Memory that is allocated but never freed. The program frees the whole task list in `app_free`, frees
the history array with `history_free`, frees temporary sort arrays, and `jw_free` releases the JSON
buffer after each response. `http_response_free` releases every response body.

**9. Why are header guards used?**
`#ifndef TASK_H / #define TASK_H / #endif` prevents a header from being included twice in one
translation unit, which would otherwise cause duplicate declarations and redefinition errors.

**10. What is the difference between `fwrite` of a struct and writing fields individually?**
Writing a raw struct also writes compiler padding bytes, which can differ between compilers and
architectures. `storage.c` writes each member individually, so the file layout is fixed by the code
and not by the compiler.

**11. What do the file modes "rb" and "wb" mean?**
`rb` opens an existing file for binary reading, `wb` creates or truncates a file for binary writing.
Binary mode matters on systems that translate line endings in text mode; it also documents that the
file is not meant to be read as text.

**12. Why did you choose `enum` for category, importance and status?**
Enums give names to a small closed set of values, make the code readable (`ST_MISSED` instead of
`2`) and let the compiler warn about invalid use. Because stored files come from outside the
program, values are still validated after loading.

**13. What does `static` do in your code?**
At file scope it gives a function internal linkage, so helper functions such as `write_task_fields`,
`merge_run` or `load_tasks` are private to their module. This keeps the public interface in the
header small and prevents name clashes.

**14. What is the purpose of the `size_t` type?**
It is the unsigned type used for sizes and counts, and it is what `sizeof`, `strlen` and the memory
functions return and expect. Using it avoids signed/unsigned warnings and overflow on large sizes.

**15. How does your program avoid buffer overflows?**
All string copies use bounded helpers (`util_copy` with a destination size, `snprintf` with
`sizeof`). JSON input is decoded into fixed buffers with an explicit limit, and field values are
truncated to the destination size. `safe` copies always terminate the string.

**16. What is the difference between `strcpy` and `snprintf`?**
`strcpy` copies without knowing the destination size, so it can overflow. `snprintf` takes the
destination size, always terminates the string and returns the length that would have been needed.
This project uses `snprintf`/`util_copy` throughout.

**17. What is `const` doing in your function signatures?**
It documents and enforces that the function will not modify the pointed-to data, for example
`int task_count(const Task *head)`. It also allows callers to pass `const` objects without a cast.

**18. How is the program structured into modules?**
Each concern has a `.c` and `.h` pair: tasks and the linked list, priority, forgotten-pattern
analysis, reports, storage, authentication, HTTP, JSON, utilities and the seed data. `main.c`
contains only routing and request handlers. The headers are the public interfaces.

---

## B. Data structures and algorithms

**19. Why a singly linked list rather than an array of tasks?**
Tasks are added and removed one at a time and their number is not known in advance. A linked list
inserts at the tail and removes by id without shifting elements, and each node is allocated on
demand. The cost is O(n) traversal, which is acceptable for a personal task list and is the standard
trade-off taught in the syllabus.

**20. How would you make insertion O(1)?**
Keep a tail pointer in the list structure (`App` already stores the head), or maintain a doubly
linked list and insert before the head. Sorting would still need O(n log n).

**21. Why does the project sort an array of pointers instead of relinking the list?**
Relinking a linked list in merge sort requires careful pointer surgery in the split step. Sorting
pointers is simpler to read and verify, keeps the nodes in place and is stable. The result is the
same ordered output, and the complexity is identical: O(n log n).

**22. Explain your merge sort.**
Split the array in half, sort both halves recursively, then merge them by repeatedly taking the
smaller front element. Merging is stable because ties take the left element first. Space is O(n) for
the temporary array and the recursion depth is O(log n).

**23. Why not quick sort?**
Quick sort has a better average constant but a worst case of O(n²) and is not stable. A task list
should never degrade, and stability (equal priorities keep their due-date order) is useful here.
Merge sort gives a guaranteed O(n log n) and stability.

**24. When is binary search valid, and where do you use it?**
Only on data sorted by the search key. `lookup_task` builds an array sorted by id and calls
`task_binary_search` when the list has eight or more tasks; smaller lists use the linear
`task_find`. Binary search is O(log n) after the O(n log n) sort.

**25. How do you sort by priority and break ties?**
The comparator returns score descending, then compares due dates, then ids. Because the sort is
stable and the comparator fully orders equal scores, the output is deterministic.

**26. What is the complexity of your dashboard?**
One O(n) traversal for the counters, one O(h) pass over history for the weekly series, and a sort of
the open tasks to pick the top three, so O(n log n + h) overall.

**27. How do you compute the priority score?**
`0.40 × importance + 0.30 × missed + 0.20 × urgency + 0.10 × age`, each component normalised to
0–100. Importance is 25/50/75/100; missed is `100 − 60/(misses + 0.5)`; urgency is 100 when
overdue, 96 today and decays with the days remaining; age is 10 points per pending day, capped at
100. The rounded result is 0–100 and maps to Critical/High/Medium/Low.

**28. Why those weights?**
Importance dominates because a critical task matters even if it is new. Missed frequency is the
second largest because repeated failure is the problem the project targets. Urgency is time
pressure, which can change daily. Age punishes long-neglected pending work, which is a weak but real
signal, so it gets the smallest weight. The weights sum to 100%.

**29. Why is the missed weight a curve rather than a straight line?**
A linear count would let five misses on a trivial task outrank one miss on a critical task. The
saturating curve means the first miss matters most, the difference between four and five is small,
and the component never exceeds 100.

**30. How is the priority kept up to date when dates change?**
Urgency and age depend on today's date, so `priority_recalculate` runs after every mutation and
after loading the data files at start-up.

---

## C. Project-specific

**31. How does the forgotten-pattern engine work?**
Marking a task missed increments `times_missed`, sets the status to Missed, records
`last_missed_on` and appends a `MISSED` event to `history.dat`. `forgotten_collect` then selects
tasks with at least two misses in descending order, `forgotten_category_stats` sums misses per
category, and `forgotten_trend` counts missed events in four seven-day windows. The rule functions
translate those numbers into advice.

**32. Are the recommendations random or templated?**
Neither random nor fixed sample text: each rule reads real values and prints them. For example the
sentence *"Your Financial tasks have the highest missed frequency (15 misses across 6 tasks)"* comes
from `forgotten_worst_category` plus the category statistics. Change the data and the sentence
changes.

**33. How does the browser talk to C?**
The C program runs a small HTTP/1.1 server on `localhost` using BSD sockets. The browser fetches
JSON endpoints such as `/api/dashboard`; `http.c` parses the request, `main.c` routes it to a
handler, and the handler writes JSON with `json.c`. There is no CGI, Node or Python bridge.

**34. Why not just do the calculations in JavaScript?**
The requirement — and the academic value — is that the logic lives in C. Keeping scores, patterns
and reports on the server also means the same rules apply everywhere, the browser cannot tamper
with them, and the CSV export is produced from the same code path.

**35. How is data persisted?**
`storage_save_tasks` and `storage_save_history` rewrite the binary files after every mutation.
Each file begins with a magic string, a version and a record count, and each record is written field
by field. `storage_load` validates the header and every read; a bad file is renamed to `.bak` and
rebuilt.

**36. What happens if a data file is corrupted or missing?**
Missing: the app starts with an empty list and creates fresh files on the first save. Corrupted: the
header or a record read fails, the file is renamed to `tasks.dat.bak`, the list is cleared, and a
flag makes the Settings page and the server banner report the recovery. The program never crashes
because of it.

**37. How are duplicate task IDs prevented?**
`App.next_id` is derived from the maximum id in the file (`task_next_id`) plus one and is
incremented for every new task. Because all creation goes through `handle_task_create`, no two live
tasks can share an id.

**38. What validation happens on the server, and why both sides?**
The browser validates for fast feedback (empty title, date format, duration range). The C server
repeats every check independently — `date_is_valid`, `time_is_valid`, title length, duration range,
enum names — because a request can be sent without the page. Server validation is the authoritative one.

**39. How are passwords stored?**
Never in plain text. `users.dat` holds a random 16-byte salt and a SHA-256 digest iterated 513 times
over `salt|password|salt`. Verification recomputes the digest and compares it in constant time with
`secure_compare`.

**40. Why not use a library such as OpenSSL?**
The project must build with only a C compiler, without external dependencies, so a self-contained
SHA-256 implementation (verified against the standard `"abc"` test vector in `--selftest`) is used.
In a production system a vetted library would be preferable.

**41. How does authentication work across requests?**
`POST /api/login` verifies the credentials and returns a 64-character random token stored in an
in-memory session table with a twelve-hour expiry. The browser sends it in the `X-Session-Token`
header; `auth_validate` checks it for every protected endpoint. Logging out clears the session.

**42. Why do sessions not survive a restart?**
They are deliberately kept in memory: a restart signs everyone out. Persisting tokens would add a
second secret-bearing file for little benefit in a single-user local application.

**43. How would you add a new category?**
Add the enum value in `task.h`, a name in `task_category_name` and an entry in
`task_category_from_name`, extend the array size in `forgotten.h` if needed, and add the option to
the list returned by `/api/meta`. The frontend builds its dropdowns from that endpoint, so no
front-end edit is required.

**44. How would you add a recurring task?**
Add fields for recurrence and next occurrence, and a function that creates the next instance when
one is completed. The priority and pattern engines need no change because they operate on ordinary
tasks.

**45. How do you handle a task whose due date has passed but was never marked?**
`priority_days_left` returns a negative number. The task is reported as overdue on the dashboard and
included in `/api/missed`, and urgency is set to 100, but its miss counter only increases when the
user explicitly marks it missed. That distinction keeps the statistics honest.

---

## D. Design, testing and evaluation

**46. Why a local HTTP server instead of a native GUI toolkit?**
It keeps the C code free of platform-specific GUI dependencies while still giving a modern
interface. The same binary runs on Linux, macOS and WSL, and the browser already provides layout,
accessibility and input handling. The trade-off is that the app needs a browser window.

**47. How is the interface kept consistent?**
A small design system in `style.css` defines one canvas colour, one surface colour, one accent, a
spacing scale, three radius values and two shadow levels. Components (`.card`, `.chip`, `.btn`,
`.field`, `.stat`) reuse those tokens, so every page looks like the same product.

**48. How did you test the application?**
Three levels: `--selftest` for the hashing, date and priority algorithms; API tests with `curl` for
authentication, filtering, sorting, creating, completing and exporting; and a browser pass through
all eight modules including search, filters, form validation, status changes, the reports toggle,
CSV download and logout. The documented cases are listed in the project documentation, section 12.

**49. What is the biggest limitation?**
It is single-user and local. A second person needs their own installation, and the server is
single-threaded. For the academic scope that is deliberate: it keeps the C code readable and the
storage model transparent.

**50. What did you learn from building it?**
That a clean separation between a C core and a thin interface is achievable without frameworks, and
that the hard parts are not the formulas but the details: date arithmetic, file-format validation,
memory ownership, and keeping validation consistent between the browser and the server.

---

### Quick demonstration script for the viva

1. `./dfltd --selftest` — show the SHA-256 vector, date round-trips and the hand-checked priority score.
2. `./dfltd --port 3000`, open the app, sign in as `student` / `task123`.
3. Dashboard — point out the weekly chart, the "Tasks You Often Forget" table and the recommendations.
4. Mark a task as missed — reopen the dashboard and show the miss counter, score and recommendation change.
5. Forgotten Patterns — show the repeated-miss table, category bars and four-week trend.
6. Priority Analysis — show the formula, weights and the per-task component breakdown.
7. My Tasks — demonstrate search, category/status filters and priority vs due-date sorting.
8. Reports — switch week/month, export a CSV and open it.
9. Stop the server, start it again, sign in — the data is unchanged.
10. Show `data/` and explain the binary header in `tasks.dat`.
