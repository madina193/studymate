import { useEffect, useState } from 'react';
import { api } from '../api';
import type { Subject } from '../types';
import { errorMessage } from '../utils';

const COLORS = ['#4f8cff', '#7c5cff', '#2ecc71', '#f1b34c', '#ff6b6b', '#21c7d4'];

export default function SubjectsPage({ onChanged }: { onChanged: () => void }) {
  const [subjects, setSubjects] = useState<Subject[]>([]);
  const [name, setName] = useState('');
  const [description, setDescription] = useState('');
  const [color, setColor] = useState(COLORS[0]);
  const [editingId, setEditingId] = useState<number | null>(null);
  const [error, setError] = useState('');

  const load = () => {
    api
      .listSubjects()
      .then(setSubjects)
      .catch((e) => setError(errorMessage(e)));
  };

  useEffect(load, []);

  const save = async () => {
    setError('');
    try {
      if (editingId) await api.updateSubject(editingId, { name, color, description });
      else await api.createSubject({ name, color, description });
      setName('');
      setDescription('');
      setColor(COLORS[0]);
      setEditingId(null);
      load();
      onChanged();
    } catch (e) {
      setError(errorMessage(e));
    }
  };

  const remove = async (subject: Subject) => {
    if (!window.confirm(`Удалить предмет «${subject.name}»? Его задачи останутся без предмета.`)) return;
    try {
      await api.deleteSubject(subject.id);
      load();
      onChanged();
    } catch (e) {
      setError(errorMessage(e));
    }
  };

  return (
    <div>
      <div className="grid cols-2">
        <div className="card">
          <h3>{editingId ? 'Редактировать предмет' : 'Новый предмет'}</h3>
          <div className="field">
            <label>Название предмета</label>
            <input value={name} onChange={(e) => setName(e.target.value)} placeholder="Например: Математический анализ" />
          </div>
          <div className="field">
            <label>Описание</label>
            <textarea value={description} onChange={(e) => setDescription(e.target.value)} />
          </div>
          <div className="field">
            <label>Цвет</label>
            <div className="row">
              {COLORS.map((c) => (
                <button
                  key={c}
                  onClick={() => setColor(c)}
                  style={{
                    width: 34,
                    height: 34,
                    background: c,
                    borderColor: color === c ? '#fff' : 'transparent',
                    borderRadius: 10,
                  }}
                />
              ))}
            </div>
          </div>
          <div className="row">
            <button className="btn-primary" disabled={!name.trim()} onClick={save}>
              {editingId ? 'Сохранить' : 'Добавить предмет'}
            </button>
            {editingId ? (
              <button
                onClick={() => {
                  setEditingId(null);
                  setName('');
                  setDescription('');
                }}
              >
                Отмена
              </button>
            ) : null}
          </div>
          {error ? <div className="error-box">{error}</div> : null}
        </div>

        <div className="card">
          <h3>Предметы ({subjects.length})</h3>
          {subjects.length === 0 ? (
            <div className="empty">Предметов пока нет — добавьте первый.</div>
          ) : (
            <div className="list">
              {subjects.map((s) => (
                <div key={s.id} className="task-item">
                  <span className="dot" style={{ background: s.color, width: 16, height: 16, borderRadius: 5 }} />
                  <div className="task-main">
                    <div className="task-title">{s.name}</div>
                    {s.description ? <div className="task-sub">{s.description}</div> : null}
                  </div>
                  <button
                    className="btn-small"
                    onClick={() => {
                      setEditingId(s.id);
                      setName(s.name);
                      setDescription(s.description);
                      setColor(s.color);
                    }}
                  >
                    Изменить
                  </button>
                  <button className="btn-small btn-danger" onClick={() => remove(s)}>
                    Удалить
                  </button>
                </div>
              ))}
            </div>
          )}
        </div>
      </div>
    </div>
  );
}