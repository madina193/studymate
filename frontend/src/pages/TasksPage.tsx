import { useEffect, useMemo, useState } from 'react';
import { api } from '../api';
import type { Priority, Subject, Task, TaskStatus } from '../types';
import { errorMessage, formatDate } from '../utils';

const emptyForm = {
  title: '',
  description: '',
  subjectId: 0,
  dueDate: '',
  priority: 'medium' as Priority,
};

const priorityLabel: Record<Priority, string> = {
  low: 'низкий',
  medium: 'средний',
  high: 'высокий',
};

export default function TasksPage({
  subjects,
  version,
  onChanged,
}: {
  subjects: Subject[];
  version: number;
  onChanged: () => void;
}) {
  const [tasks, setTasks] = useState<Task[]>([]);
  const [filterSubject, setFilterSubject] = useState('all');
  const [filterStatus, setFilterStatus] = useState('all');
  const [query, setQuery] = useState('');
  const [form, setForm] = useState(emptyForm);
  const [editingId, setEditingId] = useState<number | null>(null);
  const [error, setError] = useState('');
  const [busy, setBusy] = useState(false);

  const load = () => {
    api
      .listTasks({ subjectId: filterSubject, status: filterStatus, q: query })
      .then(setTasks)
      .catch((e) => setError(errorMessage(e)));
  };

  useEffect(load, [filterSubject, filterStatus, query, version]);

  const subjectName = useMemo(() => {
    const map = new Map(subjects.map((s) => [s.id, s]));
    return (id: number) => map.get(id)?.name ?? '';
  }, [subjects]);

  const save = async () => {
    setBusy(true);
    setError('');
    try {
      const payload = {
        title: form.title,
        description: form.description,
        subjectId: form.subjectId || 0,
        dueDate: form.dueDate,
        priority: form.priority,
      };
      if (editingId) await api.updateTask(editingId, payload);
      else await api.createTask(payload);
      setForm(emptyForm);
      setEditingId(null);
      load();
    } catch (e) {
      setError(errorMessage(e));
    } finally {
      setBusy(false);
    }
  };

  const toggle = async (task: Task) => {
    try {
      await api.toggleTask(task.id);
      load();
      onChanged();
    } catch (e) {
      setError(errorMessage(e));
    }
  };

  const remove = async (task: Task) => {
    if (!window.confirm(`Удалить задачу «${task.title}»?`)) return;
    try {
      await api.deleteTask(task.id);
      load();
      onChanged();
    } catch (e) {
      setError(errorMessage(e));
    }
  };

  return (
    <div>
      <div className="grid cols-2">
        <div className="card ai-panel">
          <h3>{editingId ? 'Редактирование задачи' : 'Новая задача'}</h3>
          <div className="field">
            <label>Название</label>
            <input
              value={form.title}
              placeholder="Например: подготовить шпаргалку по механике"
              onChange={(e) => setForm({ ...form, title: e.target.value })}
            />
          </div>
          <div className="field">
            <label>Описание</label>
            <textarea
              value={form.description}
              onChange={(e) => setForm({ ...form, description: e.target.value })}
            />
          </div>
          <div className="form-row">
            <div className="field">
              <label>Предмет</label>
              <select
                value={form.subjectId}
                onChange={(e) => setForm({ ...form, subjectId: Number(e.target.value) })}
              >
                <option value={0}>Без предмета</option>
                {subjects.map((s) => (
                  <option key={s.id} value={s.id}>
                    {s.name}
                  </option>
                ))}
              </select>
            </div>
            <div className="field">
              <label>Срок</label>
              <input
                type="date"
                value={form.dueDate}
                onChange={(e) => setForm({ ...form, dueDate: e.target.value })}
              />
            </div>
            <div className="field">
              <label>Приоритет</label>
              <select
                value={form.priority}
                onChange={(e) => setForm({ ...form, priority: e.target.value as Priority })}
              >
                <option value="low">Низкий</option>
                <option value="medium">Средний</option>
                <option value="high">Высокий</option>
              </select>
            </div>
          </div>
          <div className="row">
            <button className="btn-primary" disabled={busy || !form.title.trim()} onClick={save}>
              {editingId ? 'Сохранить изменения' : 'Добавить задачу'}
            </button>
            {editingId ? (
              <button
                onClick={() => {
                  setEditingId(null);
                  setForm(emptyForm);
                }}
              >
                Отмена
              </button>
            ) : null}
          </div>
        </div>

        <div className="card">
          <h3>Фильтры</h3>
          <div className="toolbar">
            <select value={filterSubject} onChange={(e) => setFilterSubject(e.target.value)}>
              <option value="all">Все предметы</option>
              {subjects.map((s) => (
                <option key={s.id} value={String(s.id)}>
                  {s.name}
                </option>
              ))}
            </select>
            <select value={filterStatus} onChange={(e) => setFilterStatus(e.target.value)}>
              <option value="all">Все статусы</option>
              <option value="todo">К выполнению</option>
              <option value="in_progress">В работе</option>
              <option value="done">Выполнено</option>
              <option value="overdue">Просрочено</option>
            </select>
            <input
              placeholder="Поиск по названию…"
              value={query}
              onChange={(e) => setQuery(e.target.value)}
            />
          </div>
          <div className="muted small">
            Найдено задач: <b>{tasks.length}</b>. Отметка выполнения и проценты считаются автоматически.
          </div>
        </div>
      </div>

      {error ? <div className="error-box mt">{error}</div> : null}

      <div className="list mt">
        {tasks.length === 0 ? (
          <div className="empty">Задачи не найдены. Добавьте первую задачу слева.</div>
        ) : (
          tasks.map((task) => (
            <div key={task.id} className={`task-item ${task.status === 'done' ? 'done' : ''}`}>
              <div className={`checkbox ${task.status === 'done' ? 'on' : ''}`} onClick={() => toggle(task)}>
                {task.status === 'done' ? '✓' : ''}
              </div>
              <div className="task-main">
                <div className="task-title">{task.title}</div>
                <div className="task-sub">
                  {subjectName(task.subjectId) ? `${subjectName(task.subjectId)} • ` : ''}
                  {task.dueDate ? `срок: ${formatDate(task.dueDate, false)} • ` : 'без срока • '}
                  приоритет: {priorityLabel[task.priority] ?? task.priority}
                  {task.status === 'in_progress' ? ' • в работе' : ''}
                </div>
              </div>
              <button
                className="btn-small"
                onClick={() => {
                  setEditingId(task.id);
                  setForm({
                    title: task.title,
                    description: task.description,
                    subjectId: task.subjectId,
                    dueDate: task.dueDate ? task.dueDate.slice(0, 10) : '',
                    priority: task.priority,
                  });
                  window.scrollTo({ top: 0, behavior: 'smooth' });
                }}
              >
                Изменить
              </button>
              <button className="btn-small btn-danger" onClick={() => remove(task)}>
                Удалить
              </button>
            </div>
          ))
        )}
      </div>
    </div>
  );
}