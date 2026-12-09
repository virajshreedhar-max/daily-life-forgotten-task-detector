/* ------------------------------------------------------------------
   DLFTD — static demo layer for Vercel
   ------------------------------------------------------------------
   The real application runs on a C HTTP server. Vercel cannot run that
   server, so this file re-implements the same JSON API in the browser
   with JavaScript. It uses the exact sample dataset captured from the C
   backend and keeps changes in localStorage.

   Load this file BEFORE script.js. It replaces fetch() for /api/ paths
   only; every other request goes to the network unchanged.
------------------------------------------------------------------- */
(function () {
  'use strict';

  /* ---------------------------------------------------------------- */
  /* Constants                                                        */
  /* ---------------------------------------------------------------- */
  var CATEGORIES = ['Personal', 'Education', 'Health', 'Work', 'Household', 'Financial', 'Other'];
  var IMPORTANCES = ['Low', 'Medium', 'High', 'Critical'];
  var STATUSES = ['Pending', 'Completed', 'Missed', 'Rescheduled'];
  var REMINDERS = ['None', '1 hour before', '1 day before', '3 days before', '1 week before'];
  var DAY_SHORT = ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat'];
  var DAY_FULL = ['Sunday', 'Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday'];
  var MONTH_FULL = ['January', 'February', 'March', 'April', 'May', 'June', 'July',
    'August', 'September', 'October', 'November', 'December'];
  var MONTH_SHORT = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];
  var STORAGE_KEY = 'dfltd:demo:v1';
  var TOKEN = 'demo-session-token';
  var CLAIMED_USER = 'student';
  var CLAIMED_PASS = 'task123';

  /* ---------------------------------------------------------------- */
  /* Date helpers                                                     */
  /* ---------------------------------------------------------------- */
  function pad(n) { return (n < 10 ? '0' : '') + n; }
  function toDays(iso) {
    var p = iso.split('-');
    return Math.floor(Date.UTC(Number(p[0]), Number(p[1]) - 1, Number(p[2])) / 86400000);
  }
  function fromDays(n) {
    var d = new Date(n * 86400000);
    return d.getUTCFullYear() + '-' + pad(d.getUTCMonth() + 1) + '-' + pad(d.getUTCDate());
  }
  function todayISO() {
    var d = new Date();
    return d.getFullYear() + '-' + pad(d.getMonth() + 1) + '-' + pad(d.getDate());
  }
  function nowTime() {
    var d = new Date();
    return pad(d.getHours()) + ':' + pad(d.getMinutes());
  }
  function addDays(iso, n) { return fromDays(toDays(iso) + n); }
  function diffDays(from, to) { return toDays(to) - toDays(from); }
  function dayOfWeek(iso) {
    var p = iso.split('-');
    return new Date(Date.UTC(Number(p[0]), Number(p[1]) - 1, Number(p[2]))).getUTCDay();
  }
  function isValidDate(iso) {
    if (!/^\d{4}-\d{2}-\d{2}$/.test(iso)) return false;
    return fromDays(toDays(iso)) === iso;
  }
  function isValidTime(t) { return /^([01]\d|2[0-3]):[0-5]\d$/.test(t); }
  function isoDateLabel(iso) {
    var p = iso.split('-');
    return DAY_FULL[dayOfWeek(iso)] + ', ' + Number(p[2]) + ' ' + MONTH_FULL[Number(p[1]) - 1] + ' ' + p[0];
  }

  /* ---------------------------------------------------------------- */
  /* Store                                                            */
  /* ---------------------------------------------------------------- */
  function clone(v) { return JSON.parse(JSON.stringify(v)); }

  function freshState() {
    var seed = window.DLFTD_SEED;
    return {
      tasks: clone(seed.tasks),
      history: clone(seed.history),
      settings: clone(seed.settings),
      nextId: seed.nextId,
      nextEventId: seed.nextEventId
    };
  }

  var state = null;

  function load() {
    if (state) return state;
    try {
      var raw = localStorage.getItem(STORAGE_KEY);
      if (raw) {
        var parsed = JSON.parse(raw);
        if (parsed && Array.isArray(parsed.tasks) && Array.isArray(parsed.history)) {
          state = parsed;
          return state;
        }
      }
    } catch (_) { /* ignore corrupt storage */ }
    state = freshState();
    save();
    return state;
  }

  function save() {
    try { localStorage.setItem(STORAGE_KEY, JSON.stringify(state)); } catch (_) { /* private mode */ }
  }

  function reset() { state = freshState(); save(); }

  function addHistory(task, event, date, time, priority) {
    state.history.push({
      taskId: task ? task.id : 0,
      title: task ? task.title : '',
      event: event,
      eventId: state.nextEventId++,
      date: date,
      time: time,
      priority: priority
    });
  }

  /* ---------------------------------------------------------------- */
  /* Engines (ports of priority.c / forgotten.c)                      */
  /* ---------------------------------------------------------------- */
  function importanceWeight(i) {
    return [25, 50, 75, 100][i] === undefined ? 50 : [25, 50, 75, 100][i];
  }

  function missedWeight(m) {
    if (m <= 0) return 0;
    if (m > 20) m = 20;
    var v = Math.floor(100 - 60 / (m + 0.5) + 0.5);
    return Math.max(0, Math.min(100, v));
  }

  function urgencyWeight(dueDate, status) {
    if (status === 1) return 0;
    var days = diffDays(todayISO(), dueDate);
    if (days < 0) return 100;
    if (days === 0) return 96;
    if (days <= 7) return 96 - 8 * days;
    if (days <= 30) return 36 - (days - 8);
    return 12;
  }

  function ageWeight(createdOn, status) {
    if (status === 1) return 0;
    var days = diffDays(createdOn, todayISO());
    if (days < 0) days = 0;
    if (days >= 10) return 100;
    return days * 10;
  }

  function priorityClass(score) {
    if (score >= 80) return 'Critical';
    if (score >= 60) return 'High';
    if (score >= 40) return 'Medium';
    return 'Low';
  }

  function priorityClassId(score) {
    if (score >= 80) return 3;
    if (score >= 60) return 2;
    if (score >= 40) return 1;
    return 0;
  }

  function dueLabel(t, days) {
    if (t.statusId === 1) return 'Completed ' + (t.completedOn || '');
    if (days < 0) return 'Overdue by ' + (-days) + ' ' + (-days === 1 ? 'day' : 'days');
    if (days === 0) return 'Today at ' + t.dueTime;
    if (days === 1) return 'Tomorrow at ' + t.dueTime;
    return 'In ' + days + ' days';
  }

  function recommendation(t) {
    var cat = CATEGORIES[t.categoryId] || 'Other';
    var imp = IMPORTANCES[t.importanceId] || 'Medium';
    var left = diffDays(todayISO(), t.dueDate);
    if (t.timesMissed >= 4) {
      return 'Missed ' + t.timesMissed + ' times. Break this into a smaller step and set a reminder two days before the due date.';
    }
    if (t.timesMissed === 3) {
      return 'You have missed this task three times. Consider scheduling an earlier reminder or moving it to a quieter day.';
    }
    if (t.timesMissed === 2) {
      return 'This ' + cat + ' task has slipped twice. Try pairing it with an existing daily routine.';
    }
    if (t.timesMissed === 1) {
      if (t.importanceId >= 2) {
        return 'One miss on a ' + imp + '-priority task. Confirm the reminder is set before the due time.';
      }
      return 'Missed once. A reminder one day before would keep this on track.';
    }
    if (t.statusId === 0 && left < 0) {
      return 'Overdue and not yet completed. Reschedule it to a realistic date today.';
    }
    if (t.statusId === 0 && t.importanceId >= 2 && left <= 2) {
      return 'High importance and due within two days. Reserve time for it now.';
    }
    return 'On track. Keep the current reminder setting.';
  }

  function decorate(t) {
    var imp = importanceWeight(t.importanceId);
    var mis = missedWeight(t.timesMissed);
    var urg = urgencyWeight(t.dueDate, t.statusId);
    var age = ageWeight(t.createdOn, t.statusId);
    var score = Math.floor(0.4 * imp + 0.3 * mis + 0.2 * urg + 0.1 * age + 0.5);
    score = Math.max(0, Math.min(100, score));
    var left = diffDays(todayISO(), t.dueDate);
    return {
      id: t.id,
      title: t.title,
      description: t.description,
      category: CATEGORIES[t.categoryId] || 'Other',
      categoryId: t.categoryId,
      dueDate: t.dueDate,
      dueTime: t.dueTime,
      importance: IMPORTANCES[t.importanceId] || 'Medium',
      importanceId: t.importanceId,
      duration: t.duration,
      reminder: REMINDERS[t.reminderId] || 'None',
      reminderId: t.reminderId,
      status: STATUSES[t.statusId] || 'Pending',
      statusId: t.statusId,
      timesMissed: t.timesMissed,
      timesCompleted: t.timesCompleted,
      createdOn: t.createdOn,
      completedOn: t.completedOn,
      lastMissedOn: t.lastMissedOn,
      priority: score,
      priorityClass: priorityClass(score),
      daysLeft: left,
      overdue: t.statusId !== 1 && left < 0,
      dueLabel: dueLabel(t, left),
      recommendation: recommendation(t),
      breakdown: { importance: imp, missed: mis, urgency: urg, age: age }
    };
  }

  function all() {
    return load().tasks.map(decorate);
  }

  function collectForgotten(min, max) {
    return all()
      .filter(function (t) { return t.timesMissed >= min; })
      .sort(function (a, b) { return b.timesMissed - a.timesMissed || b.priority - a.priority || a.id - b.id; })
      .slice(0, max);
  }

  var SORT = {
    priority: function (a, b) { return b.priority - a.priority || a.id - b.id; },
    due: function (a, b) {
      if (a.dueDate !== b.dueDate) return a.dueDate < b.dueDate ? -1 : 1;
      if (a.dueTime !== b.dueTime) return a.dueTime < b.dueTime ? -1 : 1;
      return a.id - b.id;
    },
    title: function (a, b) {
      var x = a.title.toLowerCase(), y = b.title.toLowerCase();
      return x < y ? -1 : (x > y ? 1 : a.id - b.id);
    },
    created: function (a, b) {
      if (a.createdOn !== b.createdOn) return a.createdOn < b.createdOn ? 1 : -1;
      return b.id - a.id;
    },
    importance: function (a, b) { return b.importanceId - a.importanceId || b.priority - a.priority; },
    missed: function (a, b) { return b.timesMissed - a.timesMissed || b.priority - a.priority; },
    id: function (a, b) { return a.id - b.id; }
  };

  function seriesForDays(days) {
    var today = todayISO();
    var out = [];
    for (var i = 0; i < days; i++) {
      var date = addDays(today, i - (days - 1));
      out.push({ date: date, label: DAY_SHORT[dayOfWeek(date)], completed: 0, missed: 0, created: 0, rescheduled: 0 });
    }
    var events = load().history;
    for (var e = 0; e < events.length; e++) {
      var ev = events[e];
      for (var d = 0; d < out.length; d++) {
        if (out[d].date !== ev.date) continue;
        if (ev.event === 'Completed') out[d].completed++;
        else if (ev.event === 'Missed') out[d].missed++;
        else if (ev.event === 'Created') out[d].created++;
        else if (ev.event === 'Rescheduled') out[d].rescheduled++;
        break;
      }
    }
    return out;
  }

  function seriesForWeeks(weeks) {
    var today = todayISO();
    var out = [];
    for (var i = 0; i < weeks; i++) {
      var start = addDays(today, -7 * (weeks - i) + 1);
      var p = start.split('-');
      out.push({
        date: start,
        label: p[2] + ' ' + MONTH_SHORT[Number(p[1]) - 1],
        completed: 0, missed: 0, created: 0, rescheduled: 0
      });
    }
    var events = load().history;
    for (var e = 0; e < events.length; e++) {
      var ev = events[e];
      for (var w = 0; w < out.length; w++) {
        var from = out[w].date;
        var to = addDays(from, 6);
        if (ev.date < from || ev.date > to) continue;
        if (ev.event === 'Completed') out[w].completed++;
        else if (ev.event === 'Missed') out[w].missed++;
        else if (ev.event === 'Created') out[w].created++;
        else if (ev.event === 'Rescheduled') out[w].rescheduled++;
        break;
      }
    }
    return out;
  }

  function countCompletedBetween(from, to) {
    return load().history.filter(function (e) {
      return e.event === 'Completed' && e.date >= from && e.date <= to;
    }).length;
  }

  function countEventOn(event, date) {
    return load().history.filter(function (e) { return e.event === event && e.date === date; }).length;
  }

  function categoryStats() {
    var stats = {};
    all().forEach(function (t) {
      var c = (t.categoryId >= 0 && t.categoryId < 7) ? t.categoryId : 6;
      if (!stats[c]) stats[c] = { category: c, taskCount: 0, missedTotal: 0, repeated: 0, pending: 0 };
      var s = stats[c];
      s.taskCount++;
      s.missedTotal += t.timesMissed;
      if (t.timesMissed >= 2) s.repeated++;
      if (t.statusId === 0 || t.statusId === 3) s.pending++;
    });
    var out = [];
    for (var i = 0; i < 7; i++) {
      out.push(stats[i] || { category: i, taskCount: 0, missedTotal: 0, repeated: 0, pending: 0 });
    }
    return out;
  }

  function worstCategory(stats) {
    var best = null;
    for (var i = 0; i < stats.length; i++) {
      if (stats[i].missedTotal <= 0) continue;
      if (!best || stats[i].missedTotal > best.missedTotal) best = stats[i];
    }
    return best;
  }

  function insights() {
    var tasks = all();
    var stats = categoryStats();
    var worst = worstCategory(stats);
    var out = [];

    var repeated = collectForgotten(3, 8);
    if (repeated.length) {
      out.push('"' + repeated[0].title + '" has been missed ' + repeated[0].timesMissed +
        ' times. It is the most repeated miss in your list.');
    }
    if (worst) {
      out.push('Your ' + CATEGORIES[worst.category] + ' tasks have the highest missed frequency (' +
        worst.missedTotal + ' misses across ' + worst.taskCount + ' tasks).');
    }

    var overdue = tasks.filter(function (t) { return t.statusId !== 1 && t.daysLeft < 0; });
    var critical = tasks.filter(function (t) { return t.statusId !== 1 && t.priority >= 80; });
    if (overdue.length) {
      var best = overdue.slice().sort(function (a, b) { return b.priority - a.priority; })[0];
      out.push('You have ' + overdue.length + ' overdue ' + (overdue.length === 1 ? 'task' : 'tasks') +
        '. Complete the most important one first: "' + best.title + '".');
    }
    if (critical.length) {
      out.push(critical.length + ' ' + (critical.length === 1 ? 'task' : 'tasks') +
        ' currently score in the Critical band (80-100). Triage those before adding new work.');
    }

    var today = todayISO();
    var fromThis = addDays(today, -6);
    var fromLast = addDays(today, -13);
    var toLast = addDays(today, -7);
    var thisWeek = 0, lastWeek = 0;
    load().history.forEach(function (e) {
      if (e.event !== 'Missed') return;
      if (e.date >= fromThis) thisWeek++;
      else if (e.date >= fromLast && e.date <= toLast) lastWeek++;
    });
    if (thisWeek < lastWeek && lastWeek > 0) {
      out.push('Your missed-task count fell from ' + lastWeek + ' to ' + thisWeek +
        ' compared with last week. Keep the same routine.');
    } else if (thisWeek > lastWeek && thisWeek > 0) {
      out.push('Missed tasks rose from ' + lastWeek + ' to ' + thisWeek +
        ' this week. Review the forgotten patterns list before planning tomorrow.');
    }

    for (var i = 0; i < stats.length; i++) {
      if (stats[i].taskCount > 0 && stats[i].missedTotal === 0) {
        out.push('No misses recorded for ' + CATEGORIES[i] + ' tasks. This category is under control.');
        break;
      }
    }
    if (!out.length) out.push('No missed tasks recorded yet. Add tasks and mark genuine misses to build a pattern.');
    return out.slice(0, 6);
  }

  /* ---------------------------------------------------------------- */
  /* Endpoint payloads                                                */
  /* ---------------------------------------------------------------- */
  function metaPayload() {
    return {
      categories: CATEGORIES.map(function (c) { return { value: c, label: c }; }),
      importances: IMPORTANCES.map(function (c) { return { value: c, label: c }; }),
      statuses: STATUSES.map(function (c) { return { value: c, label: c }; }),
      reminders: REMINDERS.map(function (c) { return { value: c, label: c }; }),
      settings: clone(load().settings),
      today: todayISO(),
      version: '1.0.0'
    };
  }

  function settingsPayload() {
    var s = load();
    return Object.assign({}, s.settings, {
      dataDir: 'browser storage (static demo)',
      taskCount: s.tasks.length,
      historyCount: s.history.length,
      storageMessage: '',
      recovered: false,
      version: '1.0.0'
    });
  }

  function notifications() {
    var tasks = all();
    var today = todayISO();
    var out = [];
    var overdue = tasks.filter(function (t) { return t.statusId !== 1 && t.daysLeft < 0; }).length;
    var critical = tasks.filter(function (t) { return t.statusId !== 1 && t.priority >= 80; }).length;
    var dueToday = tasks.filter(function (t) { return t.dueDate === today && t.statusId !== 1; }).length;
    var missedToday = tasks.filter(function (t) { return t.lastMissedOn === today; }).length;

    if (overdue > 0) {
      out.push({
        type: 'warning',
        title: 'Overdue tasks',
        text: overdue + ' tasks are overdue. Start with the highest-priority one.'
      });
    }
    if (critical > 0) {
      out.push({
        type: 'alert',
        title: 'Critical priority',
        text: critical + ' open ' + (critical === 1 ? 'task' : 'tasks') + ' in the Critical band (score 80-100).'
      });
    }
    if (missedToday > 0) {
      out.push({
        type: 'info',
        title: 'Missed today',
        text: missedToday + ' ' + (missedToday === 1 ? 'task was' : 'tasks were') + ' marked as missed today.'
      });
    }
    if (dueToday > 0) {
      out.push({
        type: 'info',
        title: 'Due today',
        text: dueToday + ' ' + (dueToday === 1 ? 'task is' : 'tasks are') + ' scheduled for today.'
      });
    }
    if (!out.length) {
      out.push({ type: 'success', title: 'All clear', text: 'Nothing overdue and no critical tasks waiting.' });
    }
    return out;
  }

  function dashboardPayload() {
    var tasks = all();
    var today = todayISO();
    var stats = { total: 0, completed: 0, pending: 0, rescheduled: 0, missed: 0, overdue: 0, todayDue: 0, critical: 0 };
    var sum = 0;
    tasks.forEach(function (t) {
      stats.total++;
      sum += t.priority;
      if (t.statusId === 1) stats.completed++;
      else if (t.statusId === 2) stats.missed++;
      else if (t.statusId === 3) stats.rescheduled++;
      else stats.pending++;
      if (t.statusId !== 1 && t.daysLeft < 0) stats.overdue++;
      if (t.statusId !== 1 && t.dueDate === today) stats.todayDue++;
      if (t.statusId !== 1 && t.priority >= 80) stats.critical++;
    });
    stats.completionRate = stats.total ? Math.floor(stats.completed * 100 / stats.total) : 0;
    stats.avgPriority = stats.total ? Math.round(sum * 10 / stats.total) / 10 : 0;
    stats.alerts = stats.overdue + stats.critical;

    var hour = new Date().getHours();
    var greeting = hour < 12 ? 'Good morning' : (hour < 17 ? 'Good afternoon' : 'Good evening');
    var categories = categoryStats().filter(function (s) { return s.taskCount > 0; })
      .map(function (s) {
        return { name: CATEGORIES[s.category], tasks: s.taskCount, missed: s.missedTotal, pending: s.pending };
      });

    return {
      today: today,
      weekday: DAY_FULL[dayOfWeek(today)],
      dateLabel: isoDateLabel(today),
      greeting: greeting,
      user: load().settings.userName,
      stats: stats,
      weekly: seriesForDays(7).map(function (d) {
        return { date: d.date, label: d.label, completed: d.completed, missed: d.missed, created: d.created };
      }),
      oftenForgotten: collectForgotten(2, 5),
      todayFocus: tasks.filter(function (t) { return t.statusId !== 1; })
        .sort(function (a, b) { return b.priority - a.priority || a.id - b.id; })
        .slice(0, 3),
      schedule: tasks.filter(function (t) { return t.dueDate === today; }).sort(SORT.due),
      notifications: notifications(),
      recommendations: insights(),
      categories: categories
    };
  }

  function tasksPayload(query) {
    var status = query.get('status') || '';
    var category = query.get('category') || '';
    var q = (query.get('q') || '').toLowerCase();
    var sort = query.get('sort') || 'priority';
    var order = query.get('order') || '';
    var total = load().tasks.length;

    var list = all().filter(function (t) {
      if (status && status.toLowerCase() !== 'all' && t.status.toLowerCase() !== status.toLowerCase()) return false;
      if (category && category.toLowerCase() !== 'all' && t.category.toLowerCase() !== category.toLowerCase()) return false;
      if (q && t.title.toLowerCase().indexOf(q) === -1 && t.description.toLowerCase().indexOf(q) === -1) return false;
      return true;
    });

    var cmp = SORT[sort] || SORT.priority;
    if (order === 'asc' || order === 'desc') {
      var asc = cmp(list[0], list[1]);
      var base = SORT[sort] || SORT.priority;
      var descending = ['priority', 'created', 'importance', 'missed'].indexOf(sort) !== -1;
      var wantDesc = order === 'desc';
      if (descending !== wantDesc) cmp = function (a, b) { return -base(a, b) || a.id - b.id; };
    }
    list.sort(cmp);
    return { tasks: list, count: list.length, total: total };
  }

  function missedPayload() {
    var list = all().filter(function (t) {
      return t.statusId === 2 || (t.statusId !== 1 && t.daysLeft < 0);
    }).sort(SORT.missed).map(function (t) {
      var copy = Object.assign({}, t);
      copy.marker = t.statusId === 2 ? 'Missed' : 'Overdue';
      return copy;
    });
    return { tasks: list, count: list.length };
  }

  function forgottenPayload() {
    var tasks = all();
    var stats = categoryStats();
    var worst = worstCategory(stats);
    var today = todayISO();
    var trend = [];
    for (var w = 0; w < 4; w++) {
      var offset = -7 * (w + 1) + 1;
      trend.push({ from: addDays(today, offset), to: addDays(today, offset + 6), missed: 0 });
    }
    load().history.forEach(function (e) {
      if (e.event !== 'Missed') return;
      for (var i = 0; i < trend.length; i++) {
        if (e.date >= trend[i].from && e.date <= trend[i].to) { trend[i].missed++; break; }
      }
    });
    var ordered = trend.slice().reverse().map(function (b) {
      var p = b.from.split('-');
      return { label: p[2] + ' ' + MONTH_FULL[Number(p[1]) - 1], missed: b.missed };
    });

    return {
      summary: {
        totalMisses: tasks.reduce(function (s, t) { return s + t.timesMissed; }, 0),
        repeatedTasks: tasks.filter(function (t) { return t.timesMissed >= 2; }).length,
        currentlyMissed: tasks.filter(function (t) { return t.statusId === 2; }).length,
        threshold: 2
      },
      repeated: collectForgotten(1, 24),
      categories: stats.map(function (s) {
        return {
          name: CATEGORIES[s.category],
          missed: s.missedTotal,
          tasks: s.taskCount,
          repeatedTasks: s.repeated,
          pending: s.pending
        };
      }),
      trend: ordered,
      insights: insights(),
      worstCategory: worst ? CATEGORIES[worst.category] : ''
    };
  }

  function priorityPayload() {
    var tasks = all();
    var sum = 0, urgent = 0;
    var buckets = [0, 0, 0, 0];
    var labels = ['Low (0-39)', 'Medium (40-59)', 'High (60-79)', 'Critical (80-100)'];
    tasks.forEach(function (t) {
      sum += t.priority;
      buckets[priorityClassId(t.priority)]++;
      if (t.priority >= load().settings.urgentThreshold && t.statusId !== 1) urgent++;
    });
    return {
      average: tasks.length ? Math.round(sum * 10 / tasks.length) / 10 : 0,
      urgentCount: urgent,
      threshold: load().settings.urgentThreshold,
      distribution: labels.map(function (l, i) { return { label: l, count: buckets[i] }; }),
      tasks: tasks.sort(SORT.priority)
    };
  }

  function reportSummary() {
    var tasks = all();
    var today = todayISO();
    var stats = { total: tasks.length, completed: 0, pending: 0, missed: 0, rescheduled: 0, overdue: 0 };
    var sum = 0;
    tasks.forEach(function (t) {
      sum += t.priority;
      if (t.statusId === 1) stats.completed++;
      else if (t.statusId === 2) stats.missed++;
      else if (t.statusId === 3) stats.rescheduled++;
      else stats.pending++;
      if (t.statusId !== 1 && t.daysLeft < 0) stats.overdue++;
    });
    stats.completionRate = stats.total ? Math.floor(stats.completed * 100 / stats.total) : 0;
    stats.totalMisses = tasks.reduce(function (s, t) { return s + t.timesMissed; }, 0);
    stats.avgPriority = stats.total ? Math.round(sum * 10 / stats.total) / 10 : 0;
    stats.completedThisWeek = countCompletedBetween(addDays(today, -6), today);
    stats.completedLastWeek = countCompletedBetween(addDays(today, -13), addDays(today, -7));
    return stats;
  }

  function reportsPayload(period) {
    var monthly = period === 'month';
    var summary = reportSummary();
    var stats = categoryStats();
    var tasks = all();
    var buckets = [0, 0, 0, 0];
    tasks.forEach(function (t) { buckets[priorityClassId(t.priority)]++; });
    var today = todayISO();
    var monthStart = today.slice(0, 8) + '01';

    return {
      period: monthly ? 'month' : 'week',
      series: monthly ? seriesForWeeks(6) : seriesForDays(7),
      summary: summary,
      categoryMissed: stats.filter(function (s) { return s.taskCount > 0; }).map(function (s) {
        return { name: CATEGORIES[s.category], missed: s.missedTotal, tasks: s.taskCount };
      }),
      priorityDistribution: ['Low', 'Medium', 'High', 'Critical'].map(function (l, i) {
        return { label: l, count: buckets[i] };
      }),
      topMissed: collectForgotten(1, 6).map(function (t) {
        return {
          title: t.title,
          category: t.category,
          timesMissed: t.timesMissed,
          priority: t.priority,
          importance: t.importance
        };
      }),
      dailyCompletion: {
        today: countEventOn('Completed', today),
        thisWeek: summary.completedThisWeek,
        thisMonth: countCompletedBetween(monthStart, today)
      }
    };
  }

  function historyPayload(query) {
    var taskId = query.get('taskId');
    var limit = Number(query.get('limit') || 60);
    if (!isFinite(limit) || limit <= 0) limit = 60;
    var events = load().history.slice().sort(function (a, b) { return b.eventId - a.eventId; });
    if (taskId) {
      var id = Number(taskId);
      events = events.filter(function (e) { return e.taskId === id; });
    }
    events = events.slice(0, limit);
    return { events: events, count: events.length };
  }

  function taskDetail(id) {
    var t = load().tasks.filter(function (x) { return x.id === id; })[0];
    if (!t) return null;
    var history = load().history.filter(function (e) { return e.taskId === id; })
      .sort(function (a, b) { return b.eventId - a.eventId; })
      .map(function (e) {
        return { event: e.event, date: e.date, time: e.time, priority: e.priority };
      });
    return { task: decorate(t), history: history };
  }

  /* ---------------------------------------------------------------- */
  /* CSV export                                                       */
  /* ---------------------------------------------------------------- */
  function csvField(v) {
    var s = String(v === null || v === undefined ? '' : v);
    return /[",\n\r]/.test(s) ? '"' + s.replace(/"/g, '""') + '"' : s;
  }
  function csv(rows) {
    return rows.map(function (r) { return r.map(csvField).join(','); }).join('\r\n') + '\r\n';
  }

  function exportPayload(type) {
    if (type === 'history') {
      var rows = [['Event ID', 'Task ID', 'Title', 'Event', 'Date', 'Time', 'Priority']];
      load().history.slice().sort(function (a, b) { return a.eventId - b.eventId; }).forEach(function (e) {
        rows.push([e.eventId, e.taskId, e.title, e.event, e.date, e.time, e.priority]);
      });
      return { name: 'dfltd-history.csv', body: csv(rows) };
    }
    if (type === 'missed') {
      var rows2 = [['ID', 'Title', 'Category', 'Due Date', 'Due Time', 'Times Missed', 'Priority', 'Status']];
      missedPayload().tasks.forEach(function (t) {
        rows2.push([t.id, t.title, t.category, t.dueDate, t.dueTime, t.timesMissed, t.priority, t.marker]);
      });
      return { name: 'dfltd-missed-tasks.csv', body: csv(rows2) };
    }
    var rows3 = [['ID', 'Title', 'Description', 'Category', 'Due Date', 'Due Time', 'Importance',
      'Duration (min)', 'Reminder', 'Status', 'Times Missed', 'Times Completed', 'Priority',
      'Priority Class', 'Created On', 'Completed On']];
    all().sort(SORT.id).forEach(function (t) {
      rows3.push([t.id, t.title, t.description, t.category, t.dueDate, t.dueTime, t.importance,
        t.duration, t.reminder, t.status, t.timesMissed, t.timesCompleted, t.priority,
        t.priorityClass, t.createdOn, t.completedOn]);
    });
    return { name: 'dfltd-tasks.csv', body: csv(rows3) };
  }

  /* ---------------------------------------------------------------- */
  /* Mutations                                                        */
  /* ---------------------------------------------------------------- */
  function findTask(id) {
    return load().tasks.filter(function (t) { return t.id === id; })[0] || null;
  }

  function categoryIdFrom(name) {
    var i = CATEGORIES.map(function (c) { return c.toLowerCase(); }).indexOf(String(name || '').toLowerCase());
    return i === -1 ? 0 : i;
  }
  function importanceIdFrom(name) {
    var i = IMPORTANCES.map(function (c) { return c.toLowerCase(); }).indexOf(String(name || '').toLowerCase());
    return i === -1 ? 1 : i;
  }
  function reminderIdFrom(name, fallback) {
    var i = REMINDERS.map(function (c) { return c.toLowerCase(); }).indexOf(String(name || '').toLowerCase());
    if (i !== -1) return i;
    var f = REMINDERS.map(function (c) { return c.toLowerCase(); }).indexOf(String(fallback || '').toLowerCase());
    return f === -1 ? 2 : f;
  }

  function createTask(body) {
    var title = String(body.title || '').trim();
    if (!title) return { error: 'A task title is required.', status: 400 };
    if (!isValidDate(body.dueDate)) return { error: 'Enter a valid due date in YYYY-MM-DD format.', status: 400 };
    var time = body.dueTime ? String(body.dueTime) : '18:00';
    if (!isValidTime(time)) return { error: 'Enter a valid due time in HH:MM format.', status: 400 };
    var duration = Number(body.duration);
    if (!isFinite(duration) || duration < 5 || duration > 600) duration = 15;

    var task = {
      id: state.nextId++,
      title: title,
      description: String(body.description || ''),
      categoryId: categoryIdFrom(body.category || 'Personal'),
      dueDate: body.dueDate,
      dueTime: time,
      importanceId: importanceIdFrom(body.importance || 'Medium'),
      duration: duration,
      reminderId: reminderIdFrom(body.reminder, state.settings.defaultReminder),
      statusId: 0,
      timesMissed: 0,
      timesCompleted: 0,
      createdOn: todayISO(),
      completedOn: '',
      lastMissedOn: ''
    };
    state.tasks.push(task);
    addHistory(task, 'Created', task.createdOn, task.dueTime, decorate(task).priority);
    save();
    return { body: { ok: true, task: decorate(task) }, status: 201 };
  }

  function updateTask(id, body) {
    var t = findTask(id);
    if (!t) return { error: 'Task not found.', status: 404 };
    if (body.title !== undefined) {
      var title = String(body.title).trim();
      if (!title) return { error: 'A task title is required.', status: 400 };
      t.title = title;
    }
    if (body.description !== undefined) t.description = String(body.description);
    if (body.dueDate !== undefined) {
      if (!isValidDate(String(body.dueDate))) return { error: 'Enter a valid due date in YYYY-MM-DD format.', status: 400 };
      t.dueDate = String(body.dueDate);
    }
    if (body.dueTime !== undefined) {
      if (!isValidTime(String(body.dueTime))) return { error: 'Enter a valid due time in HH:MM format.', status: 400 };
      t.dueTime = String(body.dueTime);
    }
    if (body.category !== undefined) t.categoryId = categoryIdFrom(body.category);
    if (body.importance !== undefined) t.importanceId = importanceIdFrom(body.importance);
    if (body.duration !== undefined) {
      var d = Number(body.duration);
      if (isFinite(d) && d >= 5 && d <= 600) t.duration = d;
    }
    if (body.reminder !== undefined) t.reminderId = reminderIdFrom(body.reminder, state.settings.defaultReminder);

    addHistory(t, 'Edited', todayISO(), nowTime(), decorate(t).priority);
    save();
    return { body: { ok: true, task: decorate(t) }, status: 200 };
  }

  function completeTask(id) {
    var t = findTask(id);
    if (!t) return { error: 'Task not found.', status: 404 };
    t.statusId = 1;
    t.completedOn = todayISO();
    t.timesCompleted++;
    addHistory(t, 'Completed', t.completedOn, nowTime(), decorate(t).priority);
    save();
    return { body: { ok: true, task: decorate(t), message: 'Task completed.' }, status: 200 };
  }

  function missTask(id) {
    var t = findTask(id);
    if (!t) return { error: 'Task not found.', status: 404 };
    t.statusId = 2;
    t.timesMissed++;
    t.lastMissedOn = todayISO();
    addHistory(t, 'Missed', t.lastMissedOn, nowTime(), decorate(t).priority);
    save();
    return { body: { ok: true, task: decorate(t), message: 'Task marked as missed.' }, status: 200 };
  }

  function rescheduleTask(id, body) {
    var t = findTask(id);
    if (!t) return { error: 'Task not found.', status: 404 };
    if (!isValidDate(String(body.dueDate || ''))) return { error: 'Enter a valid due date in YYYY-MM-DD format.', status: 400 };
    var time = body.dueTime ? String(body.dueTime) : t.dueTime;
    if (!isValidTime(time)) return { error: 'Enter a valid due time in HH:MM format.', status: 400 };
    t.dueDate = String(body.dueDate);
    t.dueTime = time;
    t.statusId = 3;
    addHistory(t, 'Rescheduled', todayISO(), nowTime(), decorate(t).priority);
    save();
    return { body: { ok: true, task: decorate(t), message: 'Task rescheduled.' }, status: 200 };
  }

  function reopenTask(id) {
    var t = findTask(id);
    if (!t) return { error: 'Task not found.', status: 404 };
    t.statusId = 0;
    t.completedOn = '';
    addHistory(t, 'Reopened', todayISO(), nowTime(), decorate(t).priority);
    save();
    return { body: { ok: true, task: decorate(t), message: 'Task moved back to pending.' }, status: 200 };
  }

  function deleteTask(id) {
    var t = findTask(id);
    if (!t) return { error: 'Task not found.', status: 404 };
    state.tasks = state.tasks.filter(function (x) { return x.id !== id; });
    addHistory(t, 'Deleted', todayISO(), nowTime(), 0);
    save();
    return { body: { ok: true, message: 'Task deleted.' }, status: 200 };
  }

  function saveSettings(body) {
    var s = state.settings;
    if (body.userName !== undefined) {
      var name = String(body.userName).trim();
      if (!name) return { error: 'Display name cannot be empty.', status: 400 };
      s.userName = name;
    }
    if (body.userRole !== undefined) s.userRole = String(body.userRole);
    if (body.weekStart !== undefined) {
      var w = Number(body.weekStart);
      if (w >= 0 && w <= 6) s.weekStart = w;
    }
    if (body.defaultReminder !== undefined) s.defaultReminder = String(body.defaultReminder);
    if (body.urgentThreshold !== undefined) {
      var th = Number(body.urgentThreshold);
      if (!isFinite(th) || th < 40 || th > 100) return { error: 'Choose a value between 40 and 100.', status: 400 };
      s.urgentThreshold = th;
    }
    if (body.showCompleted !== undefined) s.showCompleted = Boolean(body.showCompleted);
    save();
    return { body: settingsPayload(), status: 200 };
  }

  /* ---------------------------------------------------------------- */
  /* Router                                                           */
  /* ---------------------------------------------------------------- */
  function jsonResponse(data, status) {
    return new Response(JSON.stringify(data), {
      status: status || 200,
      headers: { 'Content-Type': 'application/json; charset=utf-8', 'Cache-Control': 'no-store' }
    });
  }

  function errorResponse(message, status) {
    return jsonResponse({ error: message }, status || 400);
  }

  function readBody(init) {
    if (!init || !init.body) return {};
    try { return JSON.parse(init.body); } catch (_) { return {}; }
  }

  function tokenOf(init) {
    var h = (init && init.headers) || {};
    if (h.get) return h.get('X-Session-Token') || '';
    return h['X-Session-Token'] || h['x-session-token'] || '';
  }

  function route(path, method, init) {
    load();
    var qIndex = path.indexOf('?');
    var query = new URLSearchParams(qIndex === -1 ? '' : path.slice(qIndex + 1));
    var clean = qIndex === -1 ? path : path.slice(0, qIndex);
    var body = readBody(init);

    if (clean === '/api/meta' && method === 'GET') return jsonResponse(metaPayload());

    if (clean === '/api/login' && method === 'POST') {
      if (body.username === CLAIMED_USER && body.password === CLAIMED_PASS) {
        return jsonResponse({
          ok: true,
          token: TOKEN,
          user: {
            username: CLAIMED_USER,
            name: state.settings.userName,
            role: state.settings.userRole
          }
        });
      }
      return errorResponse('Invalid username or password.', 401);
    }

    if (clean === '/api/session' && method === 'GET') {
      var valid = tokenOf(init) === TOKEN;
      return jsonResponse({
        authenticated: valid,
        user: {
          name: state.settings.userName,
          role: state.settings.userRole,
          username: valid ? CLAIMED_USER : ''
        }
      });
    }

    if (clean === '/api/logout' && method === 'POST') return jsonResponse({ ok: true });

    if (tokenOf(init) !== TOKEN) return errorResponse('Not authenticated.', 401);

    if (clean === '/api/dashboard' && method === 'GET') return jsonResponse(dashboardPayload());
    if (clean === '/api/tasks' && method === 'GET') return jsonResponse(tasksPayload(query));
    if (clean === '/api/tasks' && method === 'POST') {
      var created = createTask(body);
      return created.error ? errorResponse(created.error, created.status) : jsonResponse(created.body, created.status);
    }
    if (clean === '/api/missed' && method === 'GET') return jsonResponse(missedPayload());
    if (clean === '/api/forgotten' && method === 'GET') return jsonResponse(forgottenPayload());
    if (clean === '/api/priority' && method === 'GET') return jsonResponse(priorityPayload());
    if (clean === '/api/reports' && method === 'GET') return jsonResponse(reportsPayload(query.get('period') || 'week'));
    if (clean === '/api/history' && method === 'GET') return jsonResponse(historyPayload(query));
    if (clean === '/api/export' && method === 'GET') {
      var file = exportPayload(query.get('type') || 'tasks');
      return new Response(file.body, {
        status: 200,
        headers: {
          'Content-Type': 'text/csv; charset=utf-8',
          'Content-Disposition': 'attachment; filename="' + file.name + '"',
          'Cache-Control': 'no-store'
        }
      });
    }
    if (clean === '/api/settings' && method === 'GET') return jsonResponse(settingsPayload());
    if (clean === '/api/settings' && method === 'PUT') {
      var saved = saveSettings(body);
      return saved.error ? errorResponse(saved.error, saved.status) : jsonResponse(saved.body, saved.status);
    }
    if (clean === '/api/data/reset' && method === 'POST') {
      reset();
      return jsonResponse({ ok: true, message: 'Sample dataset restored.' });
    }

    var m = clean.match(/^\/api\/tasks\/(\d+)(\/(complete|miss|reschedule|reopen))?$/);
    if (m) {
      var id = Number(m[1]);
      var action = m[3];
      if (!action) {
        if (method === 'GET') {
          var detail = taskDetail(id);
          return detail ? jsonResponse(detail) : errorResponse('Task not found.', 404);
        }
        if (method === 'PUT') {
          var updated = updateTask(id, body);
          return updated.error ? errorResponse(updated.error, updated.status) : jsonResponse(updated.body, updated.status);
        }
        if (method === 'DELETE') {
          var removed = deleteTask(id);
          return removed.error ? errorResponse(removed.error, removed.status) : jsonResponse(removed.body, removed.status);
        }
      }
      if (action === 'complete' && method === 'POST') {
        var done = completeTask(id);
        return done.error ? errorResponse(done.error, done.status) : jsonResponse(done.body, done.status);
      }
      if (action === 'miss' && method === 'POST') {
        var missed = missTask(id);
        return missed.error ? errorResponse(missed.error, missed.status) : jsonResponse(missed.body, missed.status);
      }
      if (action === 'reschedule' && method === 'POST') {
        var moved = rescheduleTask(id, body);
        return moved.error ? errorResponse(moved.error, moved.status) : jsonResponse(moved.body, moved.status);
      }
      if (action === 'reopen' && method === 'POST') {
        var reopened = reopenTask(id);
        return reopened.error ? errorResponse(reopened.error, reopened.status) : jsonResponse(reopened.body, reopened.status);
      }
    }

    return errorResponse('Unknown API endpoint: ' + clean, 404);
  }

  /* ---------------------------------------------------------------- */
  /* fetch shim                                                       */
  /* ---------------------------------------------------------------- */
  var nativeFetch = window.fetch ? window.fetch.bind(window) : null;

  window.fetch = function (input, init) {
    var url = typeof input === 'string' ? input : (input && input.url) || '';
    if (url.indexOf('/api/') === 0) {
      var method = ((init && init.method) || 'GET').toUpperCase();
      try {
        return Promise.resolve(route(url, method, init || {}));
      } catch (err) {
        return Promise.resolve(errorResponse('Demo layer error: ' + err.message, 500));
      }
    }
    return nativeFetch ? nativeFetch(input, init) : Promise.reject(new Error('fetch is not available'));
  };

  /* ---------------------------------------------------------------- */
  /* Demo badge                                                       */
  /* ---------------------------------------------------------------- */
  function addBadge() {
    if (document.getElementById('demo-mode-badge')) return;
    var style = document.createElement('style');
    style.textContent =
      '#demo-mode-badge{position:fixed;right:16px;bottom:16px;z-index:9999;display:flex;gap:8px;' +
      'align-items:center;padding:8px 12px;border-radius:999px;font:600 12px/1.3 system-ui,sans-serif;' +
      'color:#1e293b;background:#f8fafc;border:1px solid #cbd5e1;box-shadow:0 8px 24px rgba(15,23,42,.14);' +
      'max-width:calc(100vw - 32px)}' +
      '#demo-mode-badge button{border:0;background:none;color:#64748b;font-size:14px;cursor:pointer;padding:0 0 0 2px}' +
      '@media (max-width:640px){#demo-mode-badge{left:12px;right:12px;bottom:12px;border-radius:12px;font-size:11px}}';
    document.head.appendChild(style);
    var el = document.createElement('div');
    el.id = 'demo-mode-badge';
    el.innerHTML = '<span>Static demo: sample data, saved in this browser</span>' +
      '<button type="button" aria-label="Hide demo notice">&times;</button>';
    el.querySelector('button').addEventListener('click', function () { el.remove(); });
    document.body.appendChild(el);
  }

  if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', addBadge);
  } else {
    addBadge();
  }
})();
