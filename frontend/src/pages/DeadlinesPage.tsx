import { useEffect, useState } from 'react';
import { api } from '../api';
import type { Exam, ExamKind, Subject } from '../types';
import { countdownText, daysUntil, errorMessage, formatDate } from '../utils';

const emptyForm = {
  title: '',
  subjectId: 0,
  date: '',
  kind: 'exam' as ExamKind,
  notes: '',
};

const kindLabel: Record<ExamKind, string> = {
  exam: 'Экзамен',
  test: 'Зачёт',
  deadline: 'Дедлайн',
  project: 'Проект',
};

export default function DeadlinesPage({
  subjects,
  version,
}: {
  subjects: Subject[];
  version: number;
}) {
  const [exams, setExams] = useState<Exam[]>([]);
  const [form, setForm] = useState(emptyForm);
  const [editingId, setEditingId] = useState<number | null>(null);
  const [error, setError] = useState('');

  const load = () => {
    api
      .listExams()
      .then((list) => setExams([...list].sort((a, b) => a.date.localeCompare(b.date))))
      .catch((e) => setError(errorMessage(e)));
  };

  useEffect(load, [version]);

  const save = async () => {
    setError('');
    try {
      const payload = { ...form, subjectId: form.subjectId || 0 };
      if (editingId) await api.updateExam(editingId, payload);
      else await api.createExam(payload);
      setForm(emptyForm);
      setEditingId(null);
      load();
    } catch (e) {
      setError(errorMessage(e));
    }
  };

  const remove = async (exam: Exam) => {
    if (!window.confirm(`Удалить событие «${exam.title}»?`)) return;
    try {
      await api.deleteExam(exam.id);
      load();
    } catch (e) {
      setError(errorMessage(e));
    }
  };

  return (
    <div>
      <div className="grid cols-2">
        <div className="card">
          <h3>{editingId ? 'Редактировать событие' : 'Новое событие'}</h3>
          <div className="field">
            <label>Название</label>
            <input
              value={form.title}
              placeholder="Например: Экзамен по физике"
              onChange={(e) => setForm({ ...form, title: e.target.value })}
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
              <label>Тип</label>
              <select value={form.kind} onChange={(e) => setForm({ ...form, kind: e.target.value as ExamKind })}>
                <option value="exam">Экзамен</option>
                <option value="test">Зачёт</option>
                <option value="deadline">Дедлайн</option>
                <option value="project">Проект</option>
              </select>
            </div>
            <div className="field">
              <label>Дата и время</label>
              <input
                type="datetime-local"
                value={form.date}
                onChange={(e) => setForm({ ...form, date: e.target.value })}
              />
            </div>
          </div>
          <div className="field">
            <label>Заметки</label>
            <textarea value={form.notes} onChange={(e) => setForm({ ...form, notes: e.target.value })} />
          </div>
          <div className="row">
            <button className="btn-primary" disabled={!form.title.trim() || !form.date} onClick={save}>
              {editingId ? 'Сохранить' : 'Добавить событие'}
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
          <h3>Как это работает</h3>
          <p className="muted small" style={{ lineHeight: 1.7 }}>
            Даты экзаменов, зачётов и дедлайнов попадают в раздел «Обзор»: там видно ближайшие события,
            обратный отсчёт и просроченные задачи. Все расчёты (проценты, дни до дедлайна, число
            просрочек) выполняет C++-бэкенд — без обращения к нейросети.
          </p>
          <div className="list mt">
            <div className="chip yellow">0-3 дня — срочно</div>
            <div className="chip blue">4-7 дней — скоро</div>
            <div className="chip">больше недели — есть время</div>
          </div>
        </div>
      </div>

      {error ? <div className="error-box mt">{error}</div> : null}

      <div className="card mt">
        <h3>Экзамены и дедлайны ({exams.length})</h3>
        {exams.length === 0 ? (
          <div className="empty">Событий пока нет.</div>
        ) : (
          <table>
            <thead>
              <tr>
                <th>Событие</th>
                <th>Тип</th>
                <th>Дата</th>
                <th>До события</th>
                <th></th>
              </tr>
            </thead>
            <tbody>
              {exams.map((exam) => {
                const days = daysUntil(exam.date);
                return (
                  <tr key={exam.id}>
                    <td>
                      <b>{exam.title}</b>
                      {exam.notes ? <div className="muted small">{exam.notes}</div> : null}
                    </td>
                    <td className="muted">{kindLabel[exam.kind] ?? exam.kind}</td>
                    <td className="muted">{formatDate(exam.date)}</td>
                    <td>
                      <span className={`chip ${days < 0 ? 'red' : days <= 7 ? 'yellow' : 'blue'}`}>
                        {days < 0 ? 'прошло' : countdownText(days)}
                      </span>
                    </td>
                    <td>
                      <div className="row">
                        <button
                          className="btn-small"
                          onClick={() => {
                            setEditingId(exam.id);
                            setForm({
                              title: exam.title,
                              subjectId: exam.subjectId,
                              date: exam.date,
                              kind: exam.kind,
                              notes: exam.notes,
                            });
                            window.scrollTo({ top: 0, behavior: 'smooth' });
                          }}
                        >
                          Изменить
                        </button>
                        <button className="btn-small btn-danger" onClick={() => remove(exam)}>
                          Удалить
                        </button>
                      </div>
                    </td>
                  </tr>
                );
              })}
            </tbody>
          </table>
        )}
      </div>
    </div>
  );
}