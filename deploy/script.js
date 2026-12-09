/* ------------------------------------------------------------------
   DLFTD — Daily Life Forgotten Task Detector
   Frontend controller. All calculations and data ownership live in the
   C backend; this file only renders what the API returns and captures
   user intent.
------------------------------------------------------------------- */

'use strict';

/* ------------------------------- icons ------------------------------- */
const ICON_PATHS = {
  check: '<path d="M5 12.5l4 4L19 7"/>',
  x: '<path d="M6 6l12 12M18 6L6 18"/>',
  plus: '<path d="M12 5v14M5 12h14"/>',
  edit: '<path d="M4 19.5h4L19 8.5a2.8 2.8 0 0 0-4-4L4 15.5v4z"/><path d="M13.6 6.4l4 4"/>',
  trash: '<path d="M4 7h16M9.5 7V4.8h5V7M6.5 7l.9 12.2h9.2L17.5 7"/>',
  clock: '<circle cx="12" cy="12" r="8.4"/><path d="M12 7.4V12l3 2"/>',
  alert: '<path d="M12 4.4l8.2 14.2H3.8z"/><path d="M12 9.8v4M12 16.6v.2"/>',
  bell: '<path d="M18 9a6 6 0 1 0-12 0c0 5-2 6-2 6h16s-2-1-2-6"/><path d="M10.5 19a2 2 0 0 0 3 0"/>',
  history: '<path d="M3.6 12a8.4 8.4 0 1 0 2.6-6.1"/><path d="M3.6 5.2v4h4"/><path d="M12 8.4V12l3 2"/>',
  download: '<path d="M12 4v11M8 11l4 4 4-4"/><path d="M5 19h14"/>',
  spark: '<path d="M12 3.5l1.9 4.9 4.9 1.9-4.9 1.9L12 17.1l-1.9-4.9L5.2 10.3l4.9-1.9z"/>',
  arrow: '<path d="M5 12h14M13.5 6.5L19 12l-5.5 5.5"/>',
  target: '<circle cx="12" cy="12" r="8.4"/><circle cx="12" cy="12" r="4.4"/><circle cx="12" cy="12" r="0.6"/>',
  layers: '<path d="M12 4l8 4-8 4-8-4z"/><path d="M4 12l8 4 8-4"/><path d="M4 16l8 4 8-4"/>',
  flag: '<path d="M6 20V4h11l-1.6 4L17 12H6"/>',
  list: '<path d="M8 6h12M8 12h12M8 18h12"/><path d="M4 6h.01M4 12h.01M4 18h.01"/>',
  calendar: '<rect x="4" y="5.5" width="16" height="15" rx="2"/><path d="M8 3.5v4M16 3.5v4M4 10.5h16"/>',
  file: '<path d="M13 3.5H6.5a2 2 0 0 0-2 2v13a2 2 0 0 0 2 2h11a2 2 0 0 0 2-2V10z"/><path d="M13 3.5V10h6.5"/>',
  filter: '<path d="M4 6h16M7 12h10M10 18h4"/>',
};

function icon(name, cls = '') {
  return `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round" class="${cls}" aria-hidden="true">${ICON_PATHS[name] || ''}</svg>`;
}

/* ------------------------------- state ------------------------------- */
const state = {
  token: localStorage.getItem('dfltd:token') || '',
  meta: null,
  page: 'dashboard',
  dashboard: null,
  reportPeriod: 'week',
  filters: { q: '', category: 'all', status: 'all', sort: 'priority' },
};

/* -------------------------------- api -------------------------------- */
async function apiRequest(path, { method = 'GET', body } = {}) {
  const headers = { 'X-Session-Token': state.token };
  if (body !== undefined) headers['Content-Type'] = 'application/json';
  const res = await fetch(path, {
    method,
    headers,
    body: body !== undefined ? JSON.stringify(body) : undefined,
  });
  let data = null;
  try { data = await res.json(); } catch (_) { data = null; }
  if (res.status === 401 && !path.startsWith('/api/login')) {
    signOut(true);
    throw new Error('Your session expired. Please sign in again.');
  }
  if (!res.ok) throw new Error((data && data.error) || `Request failed (${res.status})`);
  return data;
}
const api = {
  get: (p) => apiRequest(p),
  post: (p, b) => apiRequest(p, { method: 'POST', body: b === undefined ? {} : b }),
  put: (p, b) => apiRequest(p, { method: 'PUT', body: b }),
  del: (p) => apiRequest(p, { method: 'DELETE' }),
};

/* ------------------------------ utilities ---------------------------- */
const MONTHS_SHORT = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];

function esc(value) {
  return String(value === null || value === undefined ? '' : value).replace(/[&<>"']/g, (c) => (
    { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]
  ));
}

function initials(name) {
  const parts = String(name || '').trim().split(/\s+/).filter(Boolean);
  if (!parts.length) return 'U';
  return (parts[0][0] + (parts[1] ? parts[1][0] : '')).toUpperCase();
}

function niceDate(iso, withYear = false) {
  if (!iso || iso.length !== 10) return '—';
  const [y, m, d] = iso.split('-');
  return `${Number(d)} ${MONTHS_SHORT[Number(m) - 1]}${withYear ? ` ${y}` : ''}`;
}

function plural(n, word, suffix = 's') {
  return `${n} ${word}${n === 1 ? '' : suffix}`;
}

function statusChip(status) {
  return `<span class="chip ${String(status).toLowerCase()}">${esc(status)}</span>`;
}

function priorityChip(score, cls) {
  const c = String(cls || '').toLowerCase();
  return `<span class="chip ${c}">${esc(cls)}</span>`;
}

function scoreCell(task) {
  const c = String(task.priorityClass).toLowerCase();
  return `<span class="score"><b>${task.priority}</b><span class="score-bar"><span class="score-fill ${c}" style="width:${task.priority}%"></span></span></span>`;
}

function toast(message, kind = 'info') {
  const region = document.getElementById('toast-region');
  const node = document.createElement('div');
  node.className = `toast ${kind}`;
  const glyph = kind === 'error' ? 'alert' : kind === 'success' ? 'check' : 'spark';
  node.innerHTML = `${icon(glyph)}<span>${esc(message)}</span>`;
  region.appendChild(node);
  setTimeout(() => {
    node.style.transition = 'opacity .18s ease';
    node.style.opacity = '0';
    setTimeout(() => node.remove(), 200);
  }, 3600);
}

function emptyState(title, text, actionHtml = '') {
  return `<div class="empty">${icon('layers')}<strong>${esc(title)}</strong><p>${esc(text)}</p>${actionHtml}</div>`;
}

/* ----------------------------- chart helpers ------------------------- */
function barChart(series, ariaLabel = 'Chart') {
  const w = 680;
  const h = 210;
  const left = 28;
  const right = 10;
  const top = 12;
  const bottom = 26;
  const plotW = w - left - right;
  const plotH = h - top - bottom;
  const values = series.map((d) => Math.max(d.completed || 0, d.missed || 0));
  const max = Math.max(1, ...values);
  const step = plotW / Math.max(1, series.length);
  const bw = Math.min(11, step / 4.2);

  let grid = '';
  for (let i = 0; i <= 3; i++) {
    const y = top + (plotH * i) / 3;
    const val = Math.round((max * (3 - i)) / 3);
    grid += `<line class="chart-grid-line" x1="${left}" x2="${w - right}" y1="${y}" y2="${y}"/>`;
    grid += `<text class="chart-axis" x="${left - 6}" y="${y + 3.5}" text-anchor="end">${val}</text>`;
  }

  const bars = series.map((d, i) => {
    const cx = left + step * i + step / 2;
    const ch = Math.round((plotH * (d.completed || 0)) / max);
    const mh = Math.round((plotH * (d.missed || 0)) / max);
    const chH = ch > 0 ? Math.max(2, ch) : 0;
    const mhH = mh > 0 ? Math.max(2, mh) : 0;
    return `<g>
      <rect x="${cx - bw - 1.5}" y="${top + plotH - chH}" width="${bw}" height="${chH}" rx="2" fill="#2563eb"/>
      <rect x="${cx + 1.5}" y="${top + plotH - mhH}" width="${bw}" height="${mhH}" rx="2" fill="#f97066"/>
      <text class="chart-axis" x="${cx}" y="${h - 8}" text-anchor="middle">${esc(d.label)}</text>
    </g>`;
  }).join('');

  return `<div class="chart">
    <svg viewBox="0 0 ${w} ${h}" role="img" aria-label="${esc(ariaLabel)}">${grid}${bars}</svg>
    <div class="chart-legend">
      <span><i class="swatch completed"></i>Completed</span>
      <span><i class="swatch missed"></i>Missed</span>
    </div>
  </div>`;
}

function hbarList(items, { valueKey = 'missed', labelKey = 'name', tone = 'danger', suffix = '' } = {}) {
  const max = Math.max(1, ...items.map((i) => Number(i[valueKey]) || 0));
  return `<div class="hbar-list">${items.map((item) => {
    const value = Number(item[valueKey]) || 0;
    return `<div class="hbar">
      <div class="hbar-top"><span>${esc(item[labelKey])}</span><b>${value}${suffix}</b></div>
      <div class="bar-track"><div class="bar-fill ${tone}" style="width:${Math.round((value / max) * 100)}%"></div></div>
    </div>`;
  }).join('')}</div>`;
}

function progressRing(percent) {
  const r = 34;
  const c = 2 * Math.PI * r;
  const pct = Math.max(0, Math.min(100, Number(percent) || 0));
  return `<svg class="ring" viewBox="0 0 84 84" role="img" aria-label="${pct}% complete">
    <circle class="track" cx="42" cy="42" r="${r}"/>
    <circle class="value" cx="42" cy="42" r="${r}" stroke-dasharray="${c.toFixed(1)}" stroke-dashoffset="${(c * (1 - pct / 100)).toFixed(1)}"/>
    <text x="42" y="47" text-anchor="middle" font-size="15" font-weight="600" fill="#1a2230">${pct}%</text>
  </svg>`;
}

/* ------------------------------ auth flow ---------------------------- */
function showLogin() {
  document.getElementById('auth-screen').hidden = false;
  document.getElementById('app-shell').hidden = true;
  document.getElementById('login-error').hidden = true;
  const input = document.getElementById('login-user');
  if (input) setTimeout(() => input.focus(), 30);
}

function showApp() {
  document.getElementById('auth-screen').hidden = true;
  document.getElementById('app-shell').hidden = false;
}

function applyProfile() {
  const s = (state.meta && state.meta.settings) || {};
  const name = s.userName || 'User';
  const role = s.userRole || 'Local account';
  ['side-name', 'top-name', 'menu-name'].forEach((id) => {
    const el = document.getElementById(id);
    if (el) el.textContent = name;
  });
  ['side-role', 'menu-role'].forEach((id) => {
    const el = document.getElementById(id);
    if (el) el.textContent = role;
  });
  ['side-avatar', 'top-avatar', 'menu-avatar'].forEach((id) => {
    const el = document.getElementById(id);
    if (el) el.textContent = initials(name);
  });
  const version = document.getElementById('side-version');
  if (version) version.textContent = `v${(state.meta && state.meta.version) || '1.0.0'}`;
}

async function signIn(username, password) {
  const data = await api.post('/api/login', { username, password });
  state.token = data.token;
  localStorage.setItem('dfltd:token', data.token);
  state.meta = await api.get('/api/meta');
  applyProfile();
  showApp();
  await navigate('dashboard');
}

function signOut(expired = false) {
  const token = state.token;
  state.token = '';
  localStorage.removeItem('dfltd:token');
  if (token) fetch('/api/logout', { method: 'POST', headers: { 'X-Session-Token': token } }).catch(() => {});
  closeModal();
  showLogin();
  if (expired) toast('Session expired. Please sign in again.', 'error');
}

/* ------------------------------ navigation --------------------------- */
const PAGES = {
  dashboard: renderDashboard,
  tasks: renderTasks,
  add: renderAddTask,
  missed: renderMissed,
  patterns: renderPatterns,
  priority: renderPriority,
  reports: renderReports,
  settings: renderSettings,
};

async function navigate(page) {
  if (!PAGES[page]) page = 'dashboard';
  state.page = page;
  document.querySelectorAll('.nav-item').forEach((btn) => {
    btn.classList.toggle('active', btn.dataset.page === page);
  });
  const view = document.getElementById('view');
  view.innerHTML = '<div class="page-loading">Loading…</div>';
  try {
    await PAGES[page](view);
  } catch (err) {
    view.innerHTML = `<div class="page-error">${esc(err.message || 'Could not load this page.')}</div>`;
  }
  window.scrollTo({ top: 0 });
}

/* ------------------------------ dashboard ---------------------------- */
async function renderDashboard(view) {
  const d = await api.get('/api/dashboard');
  state.dashboard = d;
  document.getElementById('topbar-date').textContent = d.dateLabel;
  setBell(d.stats.alerts);

  const firstName = String(d.user || '').split(' ')[0];
  const openTasks = d.stats.pending + d.stats.rescheduled;

  const overlooked = d.oftenForgotten.length;
  const forgotRows = d.oftenForgotten.map((t) => `
    <tr>
      <td>
        <div class="task-cell">
          <strong>${esc(t.title)}</strong>
          <span>${esc(t.category)} &middot; ${esc(t.dueLabel)}</span>
        </div>
      </td>
      <td class="num">${t.timesMissed}&times;</td>
      <td>${priorityChip(t.importance, 'outline')}</td>
      <td>${scoreCell(t)}</td>
      <td class="rec-cell">${esc(t.recommendation)}</td>
    </tr>`).join('');

  const focusItems = d.todayFocus.map((t, i) => `
    <div class="focus-item ${i === 0 ? 'top' : ''}">
      <span class="focus-rank">${i + 1}</span>
      <div class="focus-body">
        <strong>${esc(t.title)}</strong>
        <div class="focus-meta">
          ${priorityChip(t.priorityClass, t.priorityClass.toLowerCase())}
          <span>${esc(t.dueLabel)}</span>
          <span>&middot;</span>
          <span>${esc(t.category)}</span>
        </div>
      </div>
      <span class="focus-score">${t.priority}</span>
    </div>`).join('');

  const scheduleRows = d.schedule.length
    ? d.schedule.map((t) => `
        <div class="timeline-row">
          <span class="timeline-time">${esc(t.dueTime)}</span>
          <div class="timeline-body">
            <strong>${esc(t.title)}</strong>
            <span>${esc(t.category)} &middot; ${esc(t.importance)} importance</span>
          </div>
          ${statusChip(t.status)}
        </div>`).join('')
    : emptyState('Nothing scheduled today', 'Tasks with today\'s due date will appear here.');

  const insights = d.recommendations.map((text) => `
    <div class="insight">${icon('spark')}<span>${esc(text)}</span></div>`).join('');

  view.innerHTML = `
    <div class="page-head">
      <div>
        <h1>${esc(d.greeting)}, ${esc(firstName)}</h1>
        <p class="sub">${esc(d.dateLabel)} &middot; ${plural(openTasks, 'open task')}${overlooked ? ` &middot; ${plural(overlooked, 'task')} you often forget` : ''}</p>
      </div>
      <div class="page-head-actions">
        <button class="btn" data-act="go-reports">${icon('file')} View reports</button>
        <button class="btn btn-primary" data-act="go-add">${icon('plus')} Add task</button>
      </div>
    </div>

    ${d.stats.overdue > 0 ? `<div class="banner">${icon('alert')}<span><strong>${plural(d.stats.overdue, 'task')} overdue.</strong> ${esc(d.recommendations[0] || 'Start with the highest-priority one.')}</span></div>` : ''}

    <section class="stat-grid">
      <div class="stat">
        <div class="stat-label"><span>Total tasks</span>${icon('layers')}</div>
        <div class="stat-value">${d.stats.total}</div>
        <div class="stat-foot">${d.stats.completed} completed &middot; ${openTasks} open</div>
      </div>
      <div class="stat">
        <div class="stat-label"><span>Completed</span>${icon('check')}</div>
        <div class="stat-value">${d.stats.completed}</div>
        <div class="stat-foot">${d.stats.completionRate}% completion rate</div>
      </div>
      <div class="stat">
        <div class="stat-label"><span>Pending</span>${icon('clock')}</div>
        <div class="stat-value">${d.stats.pending}</div>
        <div class="stat-foot">${d.stats.todayDue} due today${d.stats.rescheduled ? ` &middot; ${d.stats.rescheduled} rescheduled` : ''}</div>
      </div>
      <div class="stat danger">
        <div class="stat-label"><span>Missed</span>${icon('alert')}</div>
        <div class="stat-value">${d.stats.missed}</div>
        <div class="stat-foot">${d.stats.overdue} overdue need attention</div>
      </div>
    </section>

    <div class="grid-2">
      <div class="stack">
        <section class="card">
          <div class="card-head">
            <h2>Weekly productivity</h2>
            <span class="hint">Completed and missed tasks, last 7 days</span>
          </div>
          <div class="card-body">${barChart(d.weekly, 'Weekly productivity')}</div>
        </section>

        <section class="card">
          <div class="card-head">
            <h2>Tasks You Often Forget</h2>
            <button class="link" data-act="go-patterns">View patterns</button>
          </div>
          ${overlooked === 0
            ? emptyState('No repeat misses recorded', 'Tasks you mark as missed twice or more are listed here with advice.')
            : `<div class="table-wrap"><table class="data">
                <thead><tr><th>Task</th><th>Missed</th><th>Importance</th><th>Priority</th><th>Recommended action</th></tr></thead>
                <tbody>${forgotRows}</tbody>
              </table></div>`}
        </section>
      </div>

      <div class="stack">
        <section class="card">
          <div class="card-head">
            <h2>Today's Focus</h2>
            <span class="hint">Highest priority</span>
          </div>
          <div class="card-body">
            ${d.todayFocus.length ? `<div class="focus-list">${focusItems}</div>` : emptyState('All clear', 'No open tasks to prioritise today.')}
          </div>
        </section>

        <section class="card">
          <div class="card-head">
            <h2>Today's Schedule</h2>
            <span class="hint">${niceDate(d.today)}</span>
          </div>
          <div class="card-body">${scheduleRows}</div>
        </section>

        <section class="card">
          <div class="card-head"><h2>Recommendations</h2><span class="hint">Rule based</span></div>
          <div class="card-body"><div class="insight-list">${insights}</div></div>
        </section>
      </div>
    </div>`;
}

/* ------------------------------- tasks ------------------------------- */
function taskRow(t) {
  const done = t.status === 'Completed';
  return `<tr data-id="${t.id}">
    <td>
      <div class="task-cell">
        <strong>${esc(t.title)}</strong>
        <div class="muted-line">
          <span>${esc(t.category)}</span>
          <span class="chip outline">${esc(t.importance)}</span>
          ${t.timesMissed > 0 ? `<span class="chip missed">${t.timesMissed}&times; missed</span>` : ''}
        </div>
      </div>
    </td>
    <td>
      <div class="task-cell">
        <strong style="font-weight:400;font-size:12.5px">${niceDate(t.dueDate)}</strong>
        <span>${esc(t.dueTime)} &middot; ${t.duration} min</span>
      </div>
    </td>
    <td>${scoreCell(t)}</td>
    <td>${statusChip(t.status)}</td>
    <td>
      <div class="row-actions">
        ${done
          ? `<button class="icon-btn" title="Reopen task" data-act="reopen" data-id="${t.id}">${icon('history')}</button>`
          : `<button class="icon-btn" title="Mark completed" data-act="complete" data-id="${t.id}">${icon('check')}</button>
             <button class="icon-btn" title="Mark as missed" data-act="miss" data-id="${t.id}">${icon('alert')}</button>`}
        <button class="icon-btn" title="Reschedule" data-act="reschedule" data-id="${t.id}">${icon('calendar')}</button>
        <button class="icon-btn" title="Task history" data-act="history" data-id="${t.id}">${icon('history')}</button>
        <button class="icon-btn" title="Edit task" data-act="edit" data-id="${t.id}">${icon('edit')}</button>
        <button class="icon-btn" title="Delete task" data-act="delete" data-id="${t.id}">${icon('trash')}</button>
      </div>
    </td>
  </tr>`;
}

async function loadTaskRows() {
  const f = state.filters;
  const params = new URLSearchParams({ status: f.status, category: f.category, sort: f.sort });
  if (f.q) params.set('q', f.q);
  const data = await api.get(`/api/tasks?${params.toString()}`);
  const rows = document.getElementById('task-rows');
  const count = document.getElementById('task-count');
  if (!rows) return;

  let tasks = data.tasks;
  const hideCompleted = Boolean(state.meta && state.meta.settings && state.meta.settings.showCompleted === false);
  if (hideCompleted && f.status === 'all') {
    tasks = tasks.filter((t) => t.status !== 'Completed');
  }

  rows.innerHTML = tasks.length
    ? tasks.map(taskRow).join('')
    : `<tr><td colspan="5">${emptyState('No tasks match these filters', 'Try clearing the search or choosing another category.')}</td></tr>`;
  if (count) count.textContent = `${tasks.length} of ${data.total} tasks`;
}

async function renderTasks(view) {
  const meta = state.meta;
  const catOptions = ['all', ...meta.categories.map((c) => c.value)]
    .map((c) => `<option value="${esc(c)}" ${state.filters.category === c ? 'selected' : ''}>${c === 'all' ? 'All categories' : esc(c)}</option>`).join('');
  const statusOptions = ['all', 'Pending', 'Completed', 'Missed', 'Rescheduled']
    .map((s) => `<option value="${esc(s)}" ${state.filters.status === s ? 'selected' : ''}>${s === 'all' ? 'All statuses' : esc(s)}</option>`).join('');
  const sortOptions = [
    ['priority', 'Priority (high to low)'],
    ['due', 'Due date (earliest)'],
    ['created', 'Recently added'],
    ['missed', 'Most missed'],
    ['title', 'Title (A–Z)'],
  ].map(([v, label]) => `<option value="${v}" ${state.filters.sort === v ? 'selected' : ''}>${label}</option>`).join('');

  view.innerHTML = `
    <div class="page-head">
      <div>
        <h1>My Tasks</h1>
        <p class="sub">Every task with its live priority score and miss count.</p>
      </div>
      <div class="page-head-actions">
        <button class="btn btn-primary" data-act="go-add">${icon('plus')} Add task</button>
      </div>
    </div>

    <section class="card">
      <div class="toolbar">
        <div class="search">
          ${icon('search')}
          <input id="task-search" type="search" placeholder="Search title or description" value="${esc(state.filters.q)}" aria-label="Search tasks" />
        </div>
        <select id="filter-category" aria-label="Filter by category">${catOptions}</select>
        <select id="filter-status" aria-label="Filter by status">${statusOptions}</select>
        <select id="filter-sort" aria-label="Sort tasks">${sortOptions}</select>
        <div class="spacer"></div>
        <span class="count" id="task-count">Loading…</span>
      </div>
      <div class="table-wrap">
        <table class="data">
          <thead>
            <tr>
              <th>Task</th><th>Due</th><th>Priority</th><th>Status</th><th style="text-align:right">Actions</th>
            </tr>
          </thead>
          <tbody id="task-rows">
            <tr><td colspan="5"><div class="page-loading">Loading tasks…</div></td></tr>
          </tbody>
        </table>
      </div>
    </section>

    <p class="sub" style="margin-top:12px;font-size:11.5px;color:var(--faint)">
      Priority score = 40% importance + 30% missed frequency + 20% urgency + 10% task age.
    </p>`;

  let timer = null;
  const schedule = () => {
    clearTimeout(timer);
    timer = setTimeout(() => loadTaskRows().catch((e) => toast(e.message, 'error')), 180);
  };

  document.getElementById('task-search').addEventListener('input', (e) => {
    state.filters.q = e.target.value.trim();
    schedule();
  });
  document.getElementById('filter-category').addEventListener('change', (e) => {
    state.filters.category = e.target.value;
    loadTaskRows().catch((err) => toast(err.message, 'error'));
  });
  document.getElementById('filter-status').addEventListener('change', (e) => {
    state.filters.status = e.target.value;
    loadTaskRows().catch((err) => toast(err.message, 'error'));
  });
  document.getElementById('filter-sort').addEventListener('change', (e) => {
    state.filters.sort = e.target.value;
    loadTaskRows().catch((err) => toast(err.message, 'error'));
  });

  await loadTaskRows();
}

/* ----------------------------- add new task -------------------------- */
function taskFormFields(task = {}, opts = {}) {
  const meta = state.meta;
  const today = meta.today;
  const value = {
    title: task.title || '',
    description: task.description || '',
    category: task.category || 'Personal',
    dueDate: task.dueDate || today,
    dueTime: task.dueTime || '18:00',
    importance: task.importance || 'Medium',
    duration: task.duration || 30,
    reminder: task.reminder || '1 day before',
  };
  const select = (name, options, selected) => `
    <select id="f-${name}" name="${name}">
      ${options.map((o) => `<option value="${esc(o)}" ${o === selected ? 'selected' : ''}>${esc(o)}</option>`).join('')}
    </select>`;

  return `<div class="form-grid">
    <div class="field span-2">
      <label for="f-title">Task title <span class="req">*</span></label>
      <input id="f-title" name="title" maxlength="120" placeholder="For example: Pay the electricity bill" value="${esc(value.title)}" autocomplete="off" />
      <p class="field-error" id="err-title"></p>
    </div>

    <div class="field span-2">
      <label for="f-description">Description</label>
      <textarea id="f-description" name="description" maxlength="480" placeholder="Optional details, context or the exact step you keep postponing.">${esc(value.description)}</textarea>
    </div>

    <div class="field">
      <label for="f-category">Category</label>
      ${select('category', meta.categories.map((c) => c.value), value.category)}
    </div>
    <div class="field">
      <label for="f-importance">Importance level</label>
      ${select('importance', meta.importances.map((i) => i.value), value.importance)}
    </div>

    <div class="field">
      <label for="f-dueDate">Due date <span class="req">*</span></label>
      <input id="f-dueDate" name="dueDate" type="date" value="${esc(value.dueDate)}" />
      <p class="field-error" id="err-dueDate"></p>
    </div>
    <div class="field">
      <label for="f-dueTime">Due time <span class="req">*</span></label>
      <input id="f-dueTime" name="dueTime" type="time" value="${esc(value.dueTime)}" />
      <p class="field-error" id="err-dueTime"></p>
    </div>

    <div class="field">
      <label for="f-duration">Estimated duration (minutes)</label>
      <input id="f-duration" name="duration" type="number" min="5" max="600" step="5" value="${esc(value.duration)}" />
      <p class="field-error" id="err-duration"></p>
    </div>
    <div class="field">
      <label for="f-reminder">Reminder preference</label>
      ${select('reminder', meta.reminders.map((r) => r.value), value.reminder)}
    </div>
  </div>`;
}

function collectTaskForm() {
  const read = (id) => {
    const el = document.getElementById(id);
    return el ? el.value.trim() : '';
  };
  return {
    title: read('f-title'),
    description: read('f-description'),
    category: read('f-category'),
    importance: read('f-importance'),
    dueDate: read('f-dueDate'),
    dueTime: read('f-dueTime'),
    duration: Number(read('f-duration')) || 0,
    reminder: read('f-reminder'),
  };
}

function validateTask(values) {
  const errors = {};
  if (!values.title) errors.title = 'Enter a task title.';
  else if (values.title.length > 120) errors.title = 'Keep the title under 120 characters.';
  if (!values.dueDate || !/^\d{4}-\d{2}-\d{2}$/.test(values.dueDate)) errors.dueDate = 'Choose a valid due date.';
  if (!values.dueTime || !/^\d{2}:\d{2}$/.test(values.dueTime)) errors.dueTime = 'Choose a due time.';
  if (!values.duration || values.duration < 5 || values.duration > 600) errors.duration = 'Duration must be between 5 and 600 minutes.';
  return errors;
}

function paintErrors(errors) {
  ['title', 'dueDate', 'dueTime', 'duration'].forEach((key) => {
    const errEl = document.getElementById(`err-${key}`);
    const inputEl = document.getElementById(`f-${key}`);
    if (errEl) errEl.textContent = errors[key] || '';
    if (inputEl) inputEl.classList.toggle('invalid', Boolean(errors[key]));
  });
}

async function renderAddTask(view) {
  view.innerHTML = `
    <div class="page-head">
      <div>
        <h1>Add New Task</h1>
        <p class="sub">The reminder and importance you choose feed directly into the priority formula.</p>
      </div>
      <div class="page-head-actions">
        <button class="btn" data-act="go-tasks">Back to tasks</button>
      </div>
    </div>

    <section class="card">
      <form id="add-task-form" novalidate>
        <div class="card-body">
          ${taskFormFields()}
          <div class="form-actions">
            <button type="button" class="btn" data-act="go-tasks">Cancel</button>
            <button type="submit" class="btn btn-primary" id="save-task-btn">${icon('check')} Save task</button>
          </div>
        </div>
      </form>
    </section>`;

  const form = document.getElementById('add-task-form');
  form.addEventListener('submit', async (e) => {
    e.preventDefault();
    const values = collectTaskForm();
    const errors = validateTask(values);
    paintErrors(errors);
    if (Object.keys(errors).length) {
      toast('Check the highlighted fields before saving.', 'error');
      return;
    }
    const btn = document.getElementById('save-task-btn');
    btn.disabled = true;
    try {
      await api.post('/api/tasks', values);
      state.filters = { q: '', category: 'all', status: 'all', sort: 'priority' };
      toast('Task added to the list.', 'success');
      await navigate('tasks');
    } catch (err) {
      toast(err.message, 'error');
      btn.disabled = false;
    }
  });
}

/* ----------------------------- missed tasks -------------------------- */
async function renderMissed(view) {
  const data = await api.get('/api/missed');
  const rows = data.tasks.map((t) => `
    <tr>
      <td>
        <div class="task-cell">
          <strong>${esc(t.title)}</strong>
          <span>${esc(t.category)} &middot; ${esc(t.importance)} importance</span>
        </div>
      </td>
      <td class="num">${t.timesMissed}&times;</td>
      <td><span class="chip ${t.marker === 'Missed' ? 'missed' : 'rescheduled'}">${esc(t.marker)}</span></td>
      <td>${niceDate(t.dueDate)}</td>
      <td>${scoreCell(t)}</td>
      <td class="rec-cell">${esc(t.recommendation)}</td>
      <td>
        <div class="row-actions">
          <button class="icon-btn" title="Mark completed" data-act="complete" data-id="${t.id}">${icon('check')}</button>
          <button class="icon-btn" title="Reschedule" data-act="reschedule" data-id="${t.id}">${icon('calendar')}</button>
          <button class="icon-btn" title="Task history" data-act="history" data-id="${t.id}">${icon('history')}</button>
        </div>
      </td>
    </tr>`).join('');

  const missedOnly = data.tasks.filter((t) => t.marker === 'Missed').length;
  const totalMisses = data.tasks.reduce((sum, t) => sum + t.timesMissed, 0);
  const repeated = data.tasks.filter((t) => t.timesMissed >= 2).length;

  view.innerHTML = `
    <div class="page-head">
      <div>
        <h1>Missed Tasks</h1>
        <p class="sub">Every recorded miss and every task that is past its due date.</p>
      </div>
      <div class="page-head-actions">
        <button class="btn" data-act="go-patterns">${icon('spark')} Analyse patterns</button>
      </div>
    </div>

    <section class="stat-grid" style="grid-template-columns:repeat(3,minmax(0,1fr))">
      <div class="stat danger">
        <div class="stat-label"><span>Marked missed</span>${icon('alert')}</div>
        <div class="stat-value">${missedOnly}</div>
        <div class="stat-foot">Tasks currently in the Missed state</div>
      </div>
      <div class="stat">
        <div class="stat-label"><span>Total misses</span>${icon('history')}</div>
        <div class="stat-value">${totalMisses}</div>
        <div class="stat-foot">Across missed and overdue tasks</div>
      </div>
      <div class="stat">
        <div class="stat-label"><span>Repeated</span>${icon('target')}</div>
        <div class="stat-value">${repeated}</div>
        <div class="stat-foot">Tasks missed two or more times</div>
      </div>
    </section>

    <section class="card">
      <div class="card-head">
        <h2>Needs attention</h2>
        <span class="hint">${data.count} ${data.count === 1 ? 'task' : 'tasks'}</span>
      </div>
      ${data.tasks.length
        ? `<div class="table-wrap"><table class="data">
            <thead><tr><th>Task</th><th>Missed</th><th>State</th><th>Due</th><th>Priority</th><th>Recommended action</th><th style="text-align:right">Actions</th></tr></thead>
            <tbody>${rows}</tbody>
          </table></div>`
        : emptyState('No missed tasks', 'Nothing is overdue and no task has been marked as missed.', '<button class="btn" data-act="go-tasks">Open task list</button>')}
    </section>`;
}

/* --------------------------- forgotten patterns ---------------------- */
async function renderPatterns(view) {
  const d = await api.get('/api/forgotten');
  const repeatedRows = d.repeated.map((t) => `
    <tr>
      <td>
        <div class="task-cell">
          <strong>${esc(t.title)}</strong>
          <span>${esc(t.category)} &middot; last missed ${t.lastMissedOn ? niceDate(t.lastMissedOn) : '—'}</span>
        </div>
      </td>
      <td class="num">${t.timesMissed}&times;</td>
      <td>${priorityChip(t.importance, 'outline')}</td>
      <td>${scoreCell(t)}</td>
      <td class="rec-cell">${esc(t.recommendation)}</td>
    </tr>`).join('');

  const categoryBars = hbarList(
    d.categories.filter((c) => c.tasks > 0).sort((a, b) => b.missed - a.missed),
    { valueKey: 'missed', labelKey: 'name', tone: 'danger', suffix: ' misses' }
  );

  view.innerHTML = `
    <div class="page-head">
      <div>
        <h1>Forgotten Patterns</h1>
        <p class="sub">Built from ${d.summary.totalMisses} recorded misses in history.dat, weighted by importance.</p>
      </div>
    </div>

    <div class="banner accent">
      ${icon('spark')}
      <span><strong>Engine finding:</strong> ${esc(d.insights[0] || 'No pattern detected yet.')}</span>
    </div>

    <section class="stat-grid" style="grid-template-columns:repeat(3,minmax(0,1fr))">
      <div class="stat danger">
        <div class="stat-label"><span>Total misses</span>${icon('alert')}</div>
        <div class="stat-value">${d.summary.totalMisses}</div>
        <div class="stat-foot">Sum of every task's miss count</div>
      </div>
      <div class="stat">
        <div class="stat-label"><span>Repeated tasks</span>${icon('target')}</div>
        <div class="stat-value">${d.summary.repeatedTasks}</div>
        <div class="stat-foot">Missed ${d.summary.threshold}+ times</div>
      </div>
      <div class="stat">
        <div class="stat-label"><span>Worst category</span>${icon('flag')}</div>
        <div class="stat-value" style="font-size:20px">${esc(d.worstCategory || '—')}</div>
        <div class="stat-foot">Highest total missed count</div>
      </div>
    </section>

    <div class="grid-2">
      <div class="stack">
        <section class="card">
          <div class="card-head">
            <h2>Tasks with recorded misses</h2>
            <span class="hint">${d.repeated.length} ${d.repeated.length === 1 ? 'task' : 'tasks'} &middot; sorted by miss count</span>
          </div>
          ${d.repeated.length
            ? `<div class="table-wrap"><table class="data">
                <thead><tr><th>Task</th><th>Missed</th><th>Importance</th><th>Priority</th><th>System recommendation</th></tr></thead>
                <tbody>${repeatedRows}</tbody>
              </table></div>`
            : emptyState('No misses recorded', 'Mark a task as missed and the engine will start tracking the pattern.')}
        </section>

        <section class="card">
          <div class="card-head">
            <h2>Missed tasks by week</h2>
            <span class="hint">Last four weeks of history</span>
          </div>
          <div class="card-body">${barChart(d.trend.map((t) => ({ label: t.label, completed: 0, missed: t.missed })), 'Missed tasks by week')}</div>
        </section>
      </div>

      <div class="stack">
        <section class="card">
          <div class="card-head"><h2>Missed by category</h2><span class="hint">All time</span></div>
          <div class="card-body">${categoryBars}</div>
        </section>

        <section class="card">
          <div class="card-head"><h2>What to do next</h2></div>
          <div class="card-body">
            <div class="insight-list">
              ${d.insights.map((text) => `<div class="insight">${icon('spark')}<span>${esc(text)}</span></div>`).join('')}
            </div>
          </div>
        </section>
      </div>
    </div>`;
}

/* --------------------------- priority analysis ----------------------- */
async function renderPriority(view) {
  const d = await api.get('/api/priority');
  const rows = d.tasks.map((t) => `
    <tr>
      <td>
        <div class="task-cell">
          <strong>${esc(t.title)}</strong>
          <span>${esc(t.category)} &middot; ${esc(t.dueLabel)}</span>
        </div>
      </td>
      <td class="num">${t.timesMissed}</td>
      <td class="num">${t.breakdown.importance}</td>
      <td class="num">${t.breakdown.missed}</td>
      <td class="num">${t.breakdown.urgency}</td>
      <td class="num">${t.breakdown.age}</td>
      <td>${scoreCell(t)}</td>
      <td>${priorityChip(t.priorityClass, t.priorityClass.toLowerCase())}</td>
    </tr>`).join('');

  const dist = hbarList(d.distribution, { valueKey: 'count', labelKey: 'label', tone: 'danger', suffix: ' tasks' });
  const criticalCount = d.distribution[3].count;

  view.innerHTML = `
    <div class="page-head">
      <div>
        <h1>Priority Analysis</h1>
        <p class="sub">How the C engine scores every task, and why the order looks the way it does.</p>
      </div>
    </div>

    <section class="card section-gap">
      <div class="card-head">
        <h2>Scoring model</h2>
        <span class="hint">Normalised to 0–100</span>
      </div>
      <div class="card-body">
        <div class="formula">
          <div class="formula-item">
            <div class="pct">40% weight</div>
            <strong>Importance</strong>
            <span>Low 25 &middot; Medium 50 &middot; High 75 &middot; Critical 100</span>
          </div>
          <div class="formula-item">
            <div class="pct">30% weight</div>
            <strong>Missed frequency</strong>
            <span>Rises with every recorded miss, capped at 100</span>
          </div>
          <div class="formula-item">
            <div class="pct">20% weight</div>
            <strong>Urgency</strong>
            <span>Higher as the due date approaches; 100 when overdue</span>
          </div>
          <div class="formula-item">
            <div class="pct">10% weight</div>
            <strong>Age of task</strong>
            <span>10 points per day pending, capped after 10 days</span>
          </div>
        </div>
        <div class="code-block" style="margin-top:14px">priority = 0.40 * importance + 0.30 * missed + 0.20 * urgency + 0.10 * age
bands    = 80-100 Critical | 60-79 High | 40-59 Medium | 0-39 Low</div>
      </div>
    </section>

    <section class="stat-grid">
      <div class="stat">
        <div class="stat-label"><span>Average score</span>${icon('target')}</div>
        <div class="stat-value">${d.average.toFixed(1)}</div>
        <div class="stat-foot">Across every stored task</div>
      </div>
      <div class="stat">
        <div class="stat-label"><span>Critical band</span>${icon('alert')}</div>
        <div class="stat-value">${criticalCount}</div>
        <div class="stat-foot">Scores of 80 or above</div>
      </div>
      <div class="stat">
        <div class="stat-label"><span>Above threshold</span>${icon('flag')}</div>
        <div class="stat-value">${d.urgentCount}</div>
        <div class="stat-foot">Open tasks scoring ${d.threshold}+</div>
      </div>
      <div class="stat">
        <div class="stat-label"><span>Tasks scored</span>${icon('layers')}</div>
        <div class="stat-value">${d.tasks.length}</div>
        <div class="stat-foot">Recomputed on every change</div>
      </div>
    </section>

    <div class="grid-2">
      <section class="card">
        <div class="card-head">
          <h2>All tasks by priority</h2>
          <span class="hint">Component weights shown</span>
        </div>
        <div class="table-wrap"><table class="data">
          <thead><tr><th>Task</th><th>Missed</th><th>Imp.</th><th>Miss</th><th>Urg.</th><th>Age</th><th>Score</th><th>Band</th></tr></thead>
          <tbody>${rows}</tbody>
        </table></div>
      </section>

      <section class="card">
        <div class="card-head"><h2>Priority distribution</h2><span class="hint">Task count per band</span></div>
        <div class="card-body">${dist}</div>
      </section>
    </div>`;
}

/* ------------------------------- reports ----------------------------- */
async function renderReports(view) {
  const d = await api.get(`/api/reports?period=${encodeURIComponent(state.reportPeriod)}`);
  const s = d.summary;

  const categoryRows = d.categoryMissed.map((c) => `
    <tr>
      <td>${esc(c.name)}</td>
      <td class="num">${c.tasks}</td>
      <td class="num">${c.missed}</td>
    </tr>`).join('');

  const topMissedRows = d.topMissed.map((t) => `
    <tr>
      <td>${esc(t.title)}</td>
      <td>${esc(t.category)}</td>
      <td class="num">${t.timesMissed}&times;</td>
      <td>${scoreCell({ priority: t.priority, priorityClass: t.priority >= 80 ? 'Critical' : t.priority >= 60 ? 'High' : t.priority >= 40 ? 'Medium' : 'Low' })}</td>
    </tr>`).join('');

  const categoryBars = hbarList(
    d.categoryMissed.slice().sort((a, b) => b.missed - a.missed),
    { valueKey: 'missed', labelKey: 'name', tone: 'danger', suffix: '' }
  );
  const priorityBars = hbarList(d.priorityDistribution, { valueKey: 'count', labelKey: 'label', tone: 'warn', suffix: '' });

  const trendText = s.completedThisWeek >= s.completedLastWeek
    ? `Completed tasks are up from ${s.completedLastWeek} to ${s.completedThisWeek} this week.`
    : `Completed tasks fell from ${s.completedLastWeek} to ${s.completedThisWeek} this week.`;

  view.innerHTML = `
    <div class="page-head">
      <div>
        <h1>Reports</h1>
        <p class="sub">Completion, forgetting and priority analytics computed from tasks.dat and history.dat.</p>
      </div>
      <div class="page-head-actions">
        <div class="segmented" role="group" aria-label="Report period">
          <button data-act="report-period" data-period="week" class="${d.period === 'week' ? 'active' : ''}">Last 7 days</button>
          <button data-act="report-period" data-period="month" class="${d.period === 'month' ? 'active' : ''}">Last 6 weeks</button>
        </div>
        <button class="btn" data-act="export" data-type="tasks">${icon('download')} Tasks CSV</button>
        <button class="btn" data-act="export" data-type="history">${icon('download')} History CSV</button>
        <button class="btn" data-act="export" data-type="missed">${icon('download')} Missed CSV</button>
      </div>
    </div>

    <section class="stat-grid">
      <div class="stat">
        <div class="stat-label"><span>Completion rate</span>${icon('target')}</div>
        <div class="stat-value">${s.completionRate}%</div>
        <div class="stat-foot">${s.completed} of ${s.totalTasks} tasks completed</div>
      </div>
      <div class="stat">
        <div class="stat-label"><span>Completed this week</span>${icon('check')}</div>
        <div class="stat-value">${s.completedThisWeek}</div>
        <div class="stat-foot">${s.completedLastWeek} last week</div>
      </div>
      <div class="stat danger">
        <div class="stat-label"><span>Total misses</span>${icon('alert')}</div>
        <div class="stat-value">${s.totalMisses}</div>
        <div class="stat-foot">${s.missed} tasks currently missed</div>
      </div>
      <div class="stat">
        <div class="stat-label"><span>Average priority</span>${icon('flag')}</div>
        <div class="stat-value">${s.avgPriority.toFixed(1)}</div>
        <div class="stat-foot">${s.overdue} overdue right now</div>
      </div>
    </section>

    <div class="grid-2">
      <div class="stack">
        <section class="card">
          <div class="card-head">
            <h2>${d.period === 'week' ? 'Daily completion' : 'Weekly completion'}</h2>
            <span class="hint">${esc(trendText)}</span>
          </div>
          <div class="card-body">${barChart(d.series, 'Completion and misses over time')}</div>
        </section>

        <section class="card">
          <div class="card-head"><h2>Category-wise forgotten tasks</h2><span class="hint">All time</span></div>
          <div class="table-wrap"><table class="data">
            <thead><tr><th>Category</th><th>Tasks</th><th>Missed count</th></tr></thead>
            <tbody>${categoryRows}</tbody>
          </table></div>
        </section>

        <section class="card">
          <div class="card-head"><h2>Most missed tasks</h2><span class="hint">Top 6</span></div>
          <div class="table-wrap"><table class="data">
            <thead><tr><th>Task</th><th>Category</th><th>Missed</th><th>Priority</th></tr></thead>
            <tbody>${topMissedRows || '<tr><td colspan="4">No misses recorded.</td></tr>'}</tbody>
          </table></div>
        </section>
      </div>

      <div class="stack">
        <section class="card">
          <div class="card-head"><h2>Productivity summary</h2></div>
          <div class="card-body">
            <div class="progress-card">
              ${progressRing(s.completionRate)}
              <div>
                <strong style="font-size:13px;display:block">Task completion percentage</strong>
                <span style="font-size:12px;color:var(--muted)">${s.completed} completed, ${s.pending} pending, ${s.rescheduled} rescheduled, ${s.missed} missed.</span>
              </div>
            </div>
            <div style="height:16px"></div>
            <dl class="kv">
              <dt>Completed today</dt><dd>${d.dailyCompletion.today}</dd>
              <dt>Completed this week</dt><dd>${d.dailyCompletion.thisWeek}</dd>
              <dt>Completed this month</dt><dd>${d.dailyCompletion.thisMonth}</dd>
              <dt>Repeated misses</dt><dd>${s.totalMisses} events recorded</dd>
            </dl>
          </div>
        </section>

        <section class="card">
          <div class="card-head"><h2>Category missed count</h2></div>
          <div class="card-body">${categoryBars}</div>
        </section>

        <section class="card">
          <div class="card-head"><h2>Priority distribution</h2></div>
          <div class="card-body">${priorityBars}</div>
        </section>
      </div>
    </div>`;
}

/* ------------------------------- settings ---------------------------- */
async function renderSettings(view) {
  const s = await api.get('/api/settings');
  state.meta.settings.userName = s.userName;
  state.meta.settings.userRole = s.userRole;
  applyProfile();

  const reminderOptions = state.meta.reminders.map((r) =>
    `<option value="${esc(r.value)}" ${r.value === s.defaultReminder ? 'selected' : ''}>${esc(r.value)}</option>`).join('');

  view.innerHTML = `
    <div class="page-head">
      <div>
        <h1>Settings</h1>
        <p class="sub">Profile, reminder defaults and local storage details.</p>
      </div>
    </div>

    <div class="grid-2">
      <div class="stack">
        <section class="card">
          <div class="card-head"><h2>Profile</h2><span class="hint">Shown in the sidebar</span></div>
          <div class="card-body">
            <form id="profile-form">
              <div class="form-grid">
                <div class="field">
                  <label for="s-name">Display name</label>
                  <input id="s-name" value="${esc(s.userName)}" maxlength="60" />
                  <p class="field-error" id="err-s-name"></p>
                </div>
                <div class="field">
                  <label for="s-role">Role or course</label>
                  <input id="s-role" value="${esc(s.userRole)}" maxlength="60" />
                </div>
                <div class="field">
                  <label for="s-week">Week starts on</label>
                  <select id="s-week">
                    <option value="1" ${s.weekStart === 1 ? 'selected' : ''}>Monday</option>
                    <option value="0" ${s.weekStart === 0 ? 'selected' : ''}>Sunday</option>
                  </select>
                </div>
                <div class="field">
                  <label for="s-reminder">Default reminder</label>
                  <select id="s-reminder">${reminderOptions}</select>
                </div>
                <div class="field">
                  <label for="s-threshold">Urgent priority threshold</label>
                  <input id="s-threshold" type="number" min="40" max="100" step="5" value="${s.urgentThreshold}" />
                  <span class="help">Tasks scoring at or above this are counted as urgent.</span>
                  <p class="field-error" id="err-s-threshold"></p>
                </div>
                <div class="field">
                  <label>Completed tasks in lists</label>
                  <div class="toggle-row" style="border:0;padding:6px 0">
                    <span>Show completed tasks in My Tasks</span>
                    <label class="switch">
                      <input id="s-show-completed" type="checkbox" ${s.showCompleted ? 'checked' : ''} />
                      <span class="switch-track"></span>
                    </label>
                  </div>
                </div>
              </div>
              <div class="form-actions">
                <button type="submit" class="btn btn-primary" id="save-settings-btn">${icon('check')} Save settings</button>
              </div>
            </form>
          </div>
        </section>

        <section class="card">
          <div class="card-head"><h2>Local data</h2><span class="hint">Managed by the C backend</span></div>
          <div class="card-body">
            <dl class="kv">
              <dt>Data directory</dt><dd>${esc(s.dataDir)}/</dd>
              <dt>Task records</dt><dd>${s.taskCount} rows in tasks.dat</dd>
              <dt>History events</dt><dd>${s.historyCount} rows in history.dat</dd>
              <dt>Storage status</dt><dd>${s.recovered ? 'A corrupt file was rebuilt from a backup.' : (s.storageMessage || 'All files written successfully.')}</dd>
              <dt>Backend</dt><dd>C server on this machine &middot; v${esc(s.version)}</dd>
            </dl>
            <div class="form-actions" style="justify-content:flex-start;flex-wrap:wrap">
              <button class="btn" data-act="export" data-type="tasks">${icon('download')} Export tasks</button>
              <button class="btn" data-act="export" data-type="history">${icon('download')} Export history</button>
              <button class="btn btn-danger" data-act="reset-data">Restore sample dataset</button>
            </div>
          </div>
        </section>
      </div>

      <div class="stack">
        <section class="card">
          <div class="card-head"><h2>How this build works</h2></div>
          <div class="card-body">
            <div class="insight-list">
              <div class="insight">${icon('layers')}<span><strong>C core.</strong> Tasks live in a singly linked list; priority, pattern detection and report maths are computed in C, never in the browser.</span></div>
              <div class="insight">${icon('history')}<span><strong>Binary storage.</strong> tasks.dat, history.dat, settings.dat and users.dat use checked headers, field-by-field writes and corrupt-file recovery.</span></div>
              <div class="insight">${icon('target')}<span><strong>Local API.</strong> This page is served by the C server on localhost and calls its JSON endpoints over HTTP.</span></div>
              <div class="insight">${icon('flag')}<span><strong>Secure profile.</strong> The password is stored as an iterated salted SHA-256 hash; sessions expire after twelve hours.</span></div>
            </div>
          </div>
        </section>

        <section class="card">
          <div class="card-head"><h2>Keyboard</h2></div>
          <div class="card-body">
            <dl class="kv">
              <dt>Search</dt><dd>Use the top bar search or / to focus it</dd>
              <dt>Close dialog</dt><dd>Escape</dd>
            </dl>
          </div>
        </section>
      </div>
    </div>`;

  document.getElementById('profile-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    const name = document.getElementById('s-name').value.trim();
    const threshold = Number(document.getElementById('s-threshold').value);
    const errName = document.getElementById('err-s-name');
    const errThreshold = document.getElementById('err-s-threshold');
    errName.textContent = '';
    errThreshold.textContent = '';
    if (!name) {
      errName.textContent = 'Display name cannot be empty.';
      return;
    }
    if (!Number.isFinite(threshold) || threshold < 40 || threshold > 100) {
      errThreshold.textContent = 'Choose a value between 40 and 100.';
      return;
    }
    const btn = document.getElementById('save-settings-btn');
    btn.disabled = true;
    try {
      const updated = await api.put('/api/settings', {
        userName: name,
        userRole: document.getElementById('s-role').value.trim(),
        weekStart: Number(document.getElementById('s-week').value),
        defaultReminder: document.getElementById('s-reminder').value,
        urgentThreshold: threshold,
        showCompleted: document.getElementById('s-show-completed').checked,
      });
      Object.assign(state.meta.settings, updated);
      applyProfile();
      toast('Settings saved.', 'success');
      await navigate('settings');
    } catch (err) {
      toast(err.message, 'error');
      btn.disabled = false;
    }
  });
}

/* ------------------------------- modals ------------------------------ */
function closeModal() {
  const root = document.getElementById('modal-root');
  if (root) root.innerHTML = '';
  document.removeEventListener('keydown', modalEscape);
}

function modalEscape(e) {
  if (e.key === 'Escape') closeModal();
}

function openModal({ title, body, footer = '', narrow = false }) {
  const root = document.getElementById('modal-root');
  root.innerHTML = `
    <div class="modal-overlay" data-modal-overlay>
      <div class="modal ${narrow ? 'narrow' : ''}" role="dialog" aria-modal="true" aria-label="${esc(title)}">
        <div class="modal-head">
          <h3>${esc(title)}</h3>
          <button class="icon-btn" data-modal-close aria-label="Close">${icon('x')}</button>
        </div>
        <div class="modal-body">${body}</div>
        ${footer ? `<div class="modal-foot">${footer}</div>` : ''}
      </div>
    </div>`;
  root.querySelector('[data-modal-overlay]').addEventListener('click', (e) => {
    if (e.target.hasAttribute('data-modal-overlay')) closeModal();
  });
  root.querySelector('[data-modal-close]').addEventListener('click', closeModal);
  document.addEventListener('keydown', modalEscape);
  return root.querySelector('.modal');
}

async function openEditModal(id) {
  const data = await api.get(`/api/tasks/${id}`);
  const t = data.task;
  openModal({
    title: 'Edit task',
    body: `<form id="edit-form">${taskFormFields(t)}</form>`,
    footer: `<button class="btn" data-modal-close>Cancel</button>
             <button class="btn btn-primary" id="edit-save">Save changes</button>`,
  });
  const modal = document.querySelector('.modal');
  modal.querySelectorAll('[data-modal-close]').forEach((el) => el.addEventListener('click', closeModal));
  document.getElementById('edit-save').addEventListener('click', async () => {
    const values = collectTaskForm();
    const errors = validateTask(values);
    paintErrors(errors);
    if (Object.keys(errors).length) return;
    const btn = document.getElementById('edit-save');
    btn.disabled = true;
    try {
      await api.put(`/api/tasks/${id}`, values);
      closeModal();
      toast('Task updated.', 'success');
      await navigate(state.page);
    } catch (err) {
      toast(err.message, 'error');
      btn.disabled = false;
    }
  });
}

function openRescheduleModal(id, task) {
  openModal({
    title: 'Reschedule task',
    narrow: true,
    body: `
      <p class="sub" style="font-size:12.5px;color:var(--muted);margin-bottom:14px">${esc(task.title)}</p>
      <div class="form-grid">
        <div class="field">
          <label for="r-date">New due date</label>
          <input id="r-date" type="date" value="${esc(task.dueDate)}" />
        </div>
        <div class="field">
          <label for="r-time">New due time</label>
          <input id="r-time" type="time" value="${esc(task.dueTime)}" />
        </div>
      </div>
      <p class="field-error" id="r-error" style="margin-top:8px"></p>`,
    footer: `<button class="btn" data-modal-close>Cancel</button>
             <button class="btn btn-primary" id="r-save">Reschedule</button>`,
  });
  document.querySelectorAll('[data-modal-close]').forEach((el) => el.addEventListener('click', closeModal));
  document.getElementById('r-save').addEventListener('click', async () => {
    const dueDate = document.getElementById('r-date').value;
    const dueTime = document.getElementById('r-time').value;
    if (!dueDate || !dueTime) {
      document.getElementById('r-error').textContent = 'Choose both a date and a time.';
      return;
    }
    try {
      await api.post(`/api/tasks/${id}/reschedule`, { dueDate, dueTime });
      closeModal();
      toast('Task rescheduled.', 'success');
      await navigate(state.page);
    } catch (err) {
      document.getElementById('r-error').textContent = err.message;
    }
  });
}

async function openHistoryModal(id) {
  const data = await api.get(`/api/tasks/${id}`);
  const t = data.task;
  const items = data.history.length
    ? data.history.map((h) => `
        <div class="history-item ${h.event.toLowerCase()}">
          <span class="hist-dot"></span>
          <div>
            <strong>${esc(h.event)}</strong>
            <span>${niceDate(h.date, true)} at ${esc(h.time)} &middot; priority at that moment: ${h.priority}</span>
          </div>
        </div>`).join('')
    : `<p class="sub" style="font-size:12.5px;color:var(--muted)">No history events recorded for this task yet.</p>`;

  openModal({
    title: 'Task history',
    body: `
      <div style="margin-bottom:14px">
        <strong style="font-size:13.5px">${esc(t.title)}</strong>
        <div class="focus-meta" style="margin-top:6px">
          ${statusChip(t.status)}
          ${priorityChip(t.priorityClass, t.priorityClass.toLowerCase())}
          <span>${t.timesMissed}&times; missed &middot; ${t.timesCompleted}&times; completed</span>
        </div>
      </div>
      <dl class="kv" style="margin-bottom:16px">
        <dt>Category</dt><dd>${esc(t.category)}</dd>
        <dt>Due</dt><dd>${niceDate(t.dueDate, true)} at ${esc(t.dueTime)}</dd>
        <dt>Created</dt><dd>${niceDate(t.createdOn, true)}</dd>
        <dt>Priority</dt><dd>${t.priority} / 100 (${esc(t.priorityClass)})</dd>
        <dt>Breakdown</dt><dd>importance ${t.breakdown.importance} &middot; missed ${t.breakdown.missed} &middot; urgency ${t.breakdown.urgency} &middot; age ${t.breakdown.age}</dd>
      </dl>
      <div class="history-list">${items}</div>`,
    footer: `<button class="btn" data-modal-close>Close</button>`,
  });
  document.querySelectorAll('[data-modal-close]').forEach((el) => el.addEventListener('click', closeModal));
}

function confirmModal({ title, message, confirmLabel = 'Confirm', danger = false, onConfirm }) {
  openModal({
    title,
    narrow: true,
    body: `<p style="font-size:13px;color:var(--ink-2);line-height:1.55">${esc(message)}</p>`,
    footer: `<button class="btn" data-modal-close>Cancel</button>
             <button class="btn ${danger ? 'btn-danger' : 'btn-primary'}" id="confirm-ok">${esc(confirmLabel)}</button>`,
  });
  document.querySelectorAll('[data-modal-close]').forEach((el) => el.addEventListener('click', closeModal));
  document.getElementById('confirm-ok').addEventListener('click', async () => {
    const btn = document.getElementById('confirm-ok');
    btn.disabled = true;
    try {
      await onConfirm();
      closeModal();
    } catch (err) {
      toast(err.message, 'error');
      btn.disabled = false;
    }
  });
}

/* --------------------------- task actions ---------------------------- */
async function findTask(id) {
  const data = await api.get(`/api/tasks/${id}`);
  return data.task;
}

async function handleTaskAction(act, id) {
  try {
    if (act === 'complete') {
      const r = await api.post(`/api/tasks/${id}/complete`);
      toast(r.message || 'Task completed.', 'success');
      await navigate(state.page);
    } else if (act === 'miss') {
      const r = await api.post(`/api/tasks/${id}/miss`);
      toast(r.message || 'Task marked as missed.', 'success');
      await navigate(state.page);
    } else if (act === 'reopen') {
      await api.post(`/api/tasks/${id}/reopen`);
      toast('Task moved back to pending.', 'success');
      await navigate(state.page);
    } else if (act === 'edit') {
      await openEditModal(id);
    } else if (act === 'reschedule') {
      const task = await findTask(id);
      openRescheduleModal(id, task);
    } else if (act === 'history') {
      await openHistoryModal(id);
    } else if (act === 'delete') {
      const task = await findTask(id);
      confirmModal({
        title: 'Delete task',
        message: `"${task.title}" will be removed permanently from tasks.dat. Its history events are kept for your records.`,
        confirmLabel: 'Delete task',
        danger: true,
        onConfirm: async () => {
          await api.del(`/api/tasks/${id}`);
          toast('Task deleted.', 'success');
          await navigate(state.page);
        },
      });
    }
  } catch (err) {
    toast(err.message, 'error');
  }
}

async function downloadCsv(type) {
  try {
    const res = await fetch(`/api/export?type=${encodeURIComponent(type)}`, {
      headers: { 'X-Session-Token': state.token },
    });
    if (!res.ok) {
      let msg = 'Export failed.';
      try { msg = (await res.json()).error || msg; } catch (_) { /* ignore */ }
      throw new Error(msg);
    }
    const blob = await res.blob();
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `dfltd-${type}.csv`;
    document.body.appendChild(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
    toast('CSV export downloaded.', 'success');
  } catch (err) {
    toast(err.message, 'error');
  }
}

/* --------------------------- notifications --------------------------- */
function setBell(count) {
  const badge = document.getElementById('bell-badge');
  if (!badge) return;
  badge.textContent = count > 99 ? '99+' : String(count);
  badge.hidden = !count;
}

function toggleNotifications() {
  const panel = document.getElementById('notif-panel');
  if (!panel.hidden) { panel.hidden = true; return; }
  const d = state.dashboard;
  if (!d) return;
  panel.innerHTML = `
    <div class="notif-head"><strong>Notifications</strong><span>${d.notifications.length} items</span></div>
    ${d.notifications.map((n) => `
      <div class="notif-item ${esc(n.type)}">
        <span class="notif-dot"></span>
        <div><strong>${esc(n.title)}</strong><p>${esc(n.text)}</p></div>
      </div>`).join('')}`;
  panel.hidden = false;
}

/* ------------------------------ listeners ---------------------------- */
function wireShell() {
  document.querySelectorAll('.nav-item').forEach((btn) => {
    btn.addEventListener('click', () => navigate(btn.dataset.page));
  });

  const loginForm = document.getElementById('login-form');
  loginForm.addEventListener('submit', async (e) => {
    e.preventDefault();
    const btn = document.getElementById('login-btn');
    const errorEl = document.getElementById('login-error');
    errorEl.hidden = true;
    btn.disabled = true;
    try {
      await signIn(
        document.getElementById('login-user').value.trim(),
        document.getElementById('login-pass').value
      );
    } catch (err) {
      errorEl.textContent = err.message;
      errorEl.hidden = false;
    } finally {
      btn.disabled = false;
    }
  });

  document.getElementById('logout-btn').addEventListener('click', () => signOut(false));

  // Account menu
  const profileBtn = document.getElementById('profile-btn');
  const profileMenu = document.getElementById('profile-menu');
  profileBtn.addEventListener('click', (e) => {
    e.stopPropagation();
    profileMenu.hidden = !profileMenu.hidden;
    document.getElementById('notif-panel').hidden = true;
  });
  document.querySelectorAll('[data-menu]').forEach((item) => {
    item.addEventListener('click', () => {
      profileMenu.hidden = true;
      if (item.dataset.menu === 'settings') navigate('settings');
      if (item.dataset.menu === 'logout') signOut(false);
    });
  });

  // Notifications
  document.getElementById('bell-btn').addEventListener('click', (e) => {
    e.stopPropagation();
    profileMenu.hidden = true;
    toggleNotifications();
  });

  document.addEventListener('click', (e) => {
    if (!profileMenu.hidden && !profileMenu.contains(e.target)) profileMenu.hidden = true;
    const panel = document.getElementById('notif-panel');
    if (!panel.hidden && !panel.contains(e.target) && !e.target.closest('#bell-btn')) panel.hidden = true;
  });

  // Global search
  const globalSearch = document.getElementById('global-search');
  let searchTimer = null;
  globalSearch.addEventListener('keydown', (e) => {
    if (e.key === 'Enter') {
      e.preventDefault();
      state.filters.q = globalSearch.value.trim();
      if (state.page !== 'tasks') navigate('tasks');
      else loadTaskRows().catch((err) => toast(err.message, 'error'));
    }
  });
  globalSearch.addEventListener('input', () => {
    clearTimeout(searchTimer);
    searchTimer = setTimeout(() => {
      state.filters.q = globalSearch.value.trim();
      if (state.page === 'tasks') loadTaskRows().catch((err) => toast(err.message, 'error'));
    }, 260);
  });

  document.addEventListener('keydown', (e) => {
    if (e.key === '/' && !e.target.closest('input, textarea, select')) {
      e.preventDefault();
      globalSearch.focus();
    }
  });

  // Delegated actions across all rendered pages
  document.getElementById('view').addEventListener('click', async (e) => {
    const el = e.target.closest('[data-act]');
    if (!el) return;
    const act = el.dataset.act;
    const id = el.dataset.id ? Number(el.dataset.id) : null;

    try {
      if (act === 'go-add') { await navigate('add'); return; }
      if (act === 'go-tasks') { await navigate('tasks'); return; }
      if (act === 'go-reports') { await navigate('reports'); return; }
      if (act === 'go-patterns') { await navigate('patterns'); return; }
      if (act === 'report-period') {
        state.reportPeriod = el.dataset.period;
        await navigate('reports');
        return;
      }
      if (act === 'export') { await downloadCsv(el.dataset.type); return; }
      if (act === 'reset-data') {
        confirmModal({
          title: 'Restore sample dataset',
          message: 'This replaces every task and history record with the bundled demonstration dataset. Your current records will be overwritten.',
          confirmLabel: 'Restore dataset',
          danger: true,
          onConfirm: async () => {
            await api.post('/api/data/reset');
            toast('Sample dataset restored.', 'success');
            await navigate('dashboard');
          },
        });
        return;
      }
      if (id) await handleTaskAction(act, id);
    } catch (err) {
      toast(err.message, 'error');
    }
  });
}

/* -------------------------------- boot ------------------------------- */
async function boot() {
  wireShell();
  try {
    state.meta = await api.get('/api/meta');
  } catch (err) {
    toast('Cannot reach the C backend. Start the server with ./dfltd.', 'error');
    showLogin();
    return;
  }

  if (state.token) {
    try {
      const session = await api.get('/api/session');
      if (session.authenticated) {
        applyProfile();
        showApp();
        await navigate('dashboard');
        return;
      }
    } catch (_) { /* fall through to login */ }
  }
  state.token = '';
  localStorage.removeItem('dfltd:token');
  applyProfile();
  showLogin();
}

document.addEventListener('DOMContentLoaded', boot);
