import { useEffect, useState } from 'react';
import { api } from '../api';
import { BarChart, DonutChart, ProgressBar, StatCard } from '../components';
import type { Stats } from '../types';
import { countdownText, errorMessage, formatDate } from '../utils';

export default function DashboardPage({ subjectsVersion }: { subjectsVersion: number }) {
  const [stats, setStats] = useState<Stats | null>(null);
  const [error, setError] = useState('');

  useEffect(() => {
    api
      .stats()
      .then(setStats)
      .catch((e) => setError(errorMessage(e)));
  }, [subjectsVersion]);

  if (error) return <div className="error-box">{error}</div>;
  if (!stats) return <div className="empty">Загрузка статистики…</div>;

  const total = stats.totals.tasks;

  return (
    <div>
      <div className="grid cols-4">
        <StatCard
          label="Всего задач"
          value={stats.totals.tasks}
          sub={`выполнено: ${stats.totals.done} • в работе: ${stats.totals.inProgress}`}
          tone="accent"
        />
        <StatCard
          label="Процент выполнения"
          value={`${stats.totals.completionRate}%`}
          sub="считается на сервере (C++)"
          tone="ok"
        />
        <StatCard
          label="Просрочено задач"
          value={stats.totals.overdue}
          sub={stats.totals.overdue > 0 ? 'требуют внимания' : 'всё в срок'}
          tone={stats.totals.overdue > 0 ? 'warn' : undefined}
        />
        <StatCard
          label="Ближайший дедлайн"
          value={stats.nearestDeadline ? stats.nearestDeadline.title.slice(0, 18) : '—'}
          sub={
            stats.nearestDeadline
              ? `${formatDate(stats.nearestDeadline.date, false)} • ${countdownText(stats.nearestDeadline.daysLeft)}`
              : 'событий нет'
          }
        />
      </div>

      <div className="grid cols-2 mt">
        <div className="card">
          <h3>
            Выполнение задач <span className="muted small">статусы</span>
          </h3>
          <DonutChart
            centerLabel="всего задач"
            centerValue={String(total)}
            items={[
              { label: 'Выполнено', value: stats.statusBreakdown.done, color: '#2ecc71' },
              { label: 'В работе', value: stats.statusBreakdown.in_progress, color: '#4f8cff' },
              { label: 'Осталось', value: stats.statusBreakdown.todo, color: '#5b6b84' },
            ]}
          />
        </div>

        <div className="card">
          <h3>
            Выполнено за 14 дней <span className="muted small">шт./день</span>
          </h3>
          <BarChart
            data={stats.doneLast14Days.map((d) => ({
              label: d.date.slice(8),
              value: d.done,
              title: `${d.date}: выполнено ${d.done}`,
            }))}
          />
          <div className="muted small" style={{ marginTop: 24 }}>
            По приоритетам: низкий — {stats.priorityBreakdown.low}, средний —{' '}
            {stats.priorityBreakdown.medium}, высокий — {stats.priorityBreakdown.high}
          </div>
        </div>
      </div>

      <div className="grid cols-2 mt">
        <div className="card">
          <h3>Прогресс по предметам</h3>
          {stats.bySubject.length === 0 ? (
            <div className="empty">Добавьте предметы и задачи — здесь появится прогресс.</div>
          ) : (
            <div className="list">
              {stats.bySubject.map((s) => (
                <div key={s.subjectId}>
                  <div className="row spread" style={{ marginBottom: 6 }}>
                    <span>
                      <span className="dot" style={{ background: s.color, display: 'inline-block', marginRight: 8 }} />
                      {s.name}
                    </span>
                    <span className="muted small">
                      {s.done}/{s.total} • {s.rate}% {s.overdue > 0 ? `• просрочено: ${s.overdue}` : ''}
                    </span>
                  </div>
                  <ProgressBar value={s.rate} />
                </div>
              ))}
            </div>
          )}
        </div>

        <div className="card">
          <h3>Ближайшие дедлайны</h3>
          {stats.upcomingDeadlines.length === 0 ? (
            <div className="empty">Ближайших дедлайнов нет.</div>
          ) : (
            <table>
              <thead>
                <tr>
                  <th>Событие</th>
                  <th>Дата</th>
                  <th>Осталось</th>
                </tr>
              </thead>
              <tbody>
                {stats.upcomingDeadlines.map((d) => (
                  <tr key={d.id}>
                    <td>
                      <span className="dot" style={{ background: d.color, display: 'inline-block', marginRight: 8 }} />
                      {d.title}
                      {d.subject ? <span className="muted small"> — {d.subject}</span> : null}
                    </td>
                    <td className="muted">{formatDate(d.date)}</td>
                    <td>
                      <span className={`chip ${d.daysLeft <= 3 ? 'red' : d.daysLeft <= 7 ? 'yellow' : 'blue'}`}>
                        {countdownText(d.daysLeft)}
                      </span>
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          )}
        </div>
      </div>

      <div className="card mt">
        <h3>
          Просроченные задачи <span className="muted small">{stats.overdueTasks.length} максимум в списке</span>
        </h3>
        {stats.overdueTasks.length === 0 ? (
          <div className="success-box">Просроченных задач нет — так держать!</div>
        ) : (
          <div className="list">
            {stats.overdueTasks.map((t) => (
              <div key={t.id} className="task-item">
                <div className="task-main">
                  <div className="task-title">{t.title}</div>
                  <div className="task-sub">
                    {t.subject ? `${t.subject} • ` : ''}срок: {formatDate(t.dueDate, false)}
                  </div>
                </div>
                <span className="chip red">{countdownText(-t.daysOverdue)}</span>
              </div>
            ))}
          </div>
        )}
      </div>
    </div>
  );
}