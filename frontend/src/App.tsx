import { useCallback, useEffect, useState } from 'react';
import { api } from './api';
import type { Subject } from './types';
import { errorMessage } from './utils';
import DashboardPage from './pages/DashboardPage';
import TasksPage from './pages/TasksPage';
import SubjectsPage from './pages/SubjectsPage';
import DeadlinesPage from './pages/DeadlinesPage';
import AssistantPage from './pages/AssistantPage';
import SettingsPage from './pages/SettingsPage';

type PageId = 'dashboard' | 'tasks' | 'deadlines' | 'subjects' | 'assistant' | 'settings';

const NAV: { id: PageId; label: string; icon: string }[] = [
  { id: 'dashboard', label: 'Обзор и статистика', icon: '📊' },
  { id: 'tasks', label: 'Задачи', icon: '✅' },
  { id: 'deadlines', label: 'Дедлайны и экзамены', icon: '📅' },
  { id: 'subjects', label: 'Предметы', icon: '📚' },
  { id: 'assistant', label: 'AI-ассистент', icon: '✨' },
  { id: 'settings', label: 'Настройки', icon: '⚙️' },
];

export default function App() {
  const [page, setPage] = useState<PageId>('dashboard');
  const [subjects, setSubjects] = useState<Subject[]>([]);
  const [version, setVersion] = useState(0);
  const [backendError, setBackendError] = useState('');

  const refresh = useCallback(() => {
    api
      .listSubjects()
      .then(setSubjects)
      .catch((e) => setBackendError(errorMessage(e)));
  }, []);

  useEffect(refresh, [refresh]);

  const bump = () => setVersion((v) => v + 1);

  return (
    <div className="app">
      <aside className="sidebar">
        <div className="brand">
          <div className="brand-logo">🎓</div>
          <div>
            <h1>StudyMate</h1>
            <p>Учебный планировщик</p>
          </div>
        </div>

        {NAV.map((item) => (
          <button
            key={item.id}
            className={`nav-btn ${page === item.id ? 'active' : ''}`}
            onClick={() => setPage(item.id)}
          >
            <span>{item.icon}</span>
            <span>{item.label}</span>
          </button>
        ))}

        <div className="sidebar-footer">
          Бэкенд: C++17 (cpp-httplib) • Фронтенд: React + TypeScript
          <br />
          AI: rout.my через серверный API-ключ
        </div>
      </aside>

      <main className="main">
        {backendError ? <div className="error-box">{backendError}</div> : null}

        {page === 'dashboard' ? (
          <>
            <div className="page-head">
              <div>
                <h2>Обзор учебного процесса</h2>
                <p>Задачи, дедлайны и прогресс — статистика считается кодом, без ИИ.</p>
              </div>
            </div>
            <DashboardPage subjectsVersion={version} />
          </>
        ) : null}

        {page === 'tasks' ? (
          <>
            <div className="page-head">
              <div>
                <h2>Задачи</h2>
                <p>Добавление, редактирование, отметка выполнения и фильтрация.</p>
              </div>
            </div>
            <TasksPage subjects={subjects} version={version} onChanged={() => { refresh(); bump(); }} />
          </>
        ) : null}

        {page === 'deadlines' ? (
          <>
            <div className="page-head">
              <div>
                <h2>Дедлайны и экзамены</h2>
                <p>Контроль сроков подготовки и ближайших событий.</p>
              </div>
            </div>
            <DeadlinesPage subjects={subjects} version={version} />
          </>
        ) : null}

        {page === 'subjects' ? (
          <>
            <div className="page-head">
              <div>
                <h2>Предметы</h2>
                <p>Учебные дисциплины, к которым привязаны задачи и экзамены.</p>
              </div>
            </div>
            <SubjectsPage onChanged={() => { refresh(); bump(); }} />
          </>
        ) : null}

        {page === 'assistant' ? (
          <>
            <div className="page-head">
              <div>
                <h2>AI-ассистент</h2>
                <p>Разбивка задач, объяснение тем и вопросы для самопроверки (rout.my).</p>
              </div>
            </div>
            <AssistantPage subjects={subjects} onTasksChanged={() => { refresh(); bump(); }} />
          </>
        ) : null}

        {page === 'settings' ? (
          <>
            <div className="page-head">
              <div>
                <h2>Настройки</h2>
                <p>Подключение к rout.my: ключ, модель, таймаут и проверка соединения.</p>
              </div>
            </div>
            <SettingsPage />
          </>
        ) : null}
      </main>
    </div>
  );
}