import type {
  AiSteps,
  ConnectionTest,
  Exam,
  QuizQuestion,
  SettingsInfo,
  Stats,
  Subject,
  Task,
} from './types';

export class ApiError extends Error {
  status: number;
  code: string;

  constructor(status: number, code: string, message: string) {
    super(message);
    this.status = status;
    this.code = code;
    this.name = 'ApiError';
  }
}

async function request<T>(path: string, init?: RequestInit): Promise<T> {
  let res: Response;
  try {
    res = await fetch(path, {
      headers: { 'Content-Type': 'application/json' },
      ...init,
    });
  } catch {
    throw new ApiError(0, 'network', 'Не удалось связаться с бэкендом. Проверьте, что сервер запущен на порту 8080.');
  }

  let body: unknown = null;
  const text = await res.text();
  if (text) {
    try {
      body = JSON.parse(text);
    } catch {
      body = null;
    }
  }

  if (!res.ok) {
    const err = (body as { error?: { code?: string; message?: string } })?.error;
    throw new ApiError(res.status, err?.code ?? 'error', err?.message ?? `Ошибка сервера (HTTP ${res.status}).`);
  }
  return body as T;
}

export const api = {
  // --- subjects ---
  listSubjects: () => request<{ subjects: Subject[] }>('/api/subjects').then((r) => r.subjects),
  createSubject: (body: Partial<Subject>) =>
    request<{ subject: Subject }>('/api/subjects', { method: 'POST', body: JSON.stringify(body) }).then((r) => r.subject),
  updateSubject: (id: number, body: Partial<Subject>) =>
    request<{ subject: Subject }>(`/api/subjects/${id}`, { method: 'PUT', body: JSON.stringify(body) }).then((r) => r.subject),
  deleteSubject: (id: number) => request<{ ok: boolean }>(`/api/subjects/${id}`, { method: 'DELETE' }),

  // --- tasks ---
  listTasks: (params: { subjectId?: string; status?: string; q?: string } = {}) => {
    const query = new URLSearchParams();
    if (params.subjectId && params.subjectId !== 'all') query.set('subjectId', params.subjectId);
    if (params.status && params.status !== 'all') query.set('status', params.status);
    if (params.q) query.set('q', params.q);
    const qs = query.toString();
    return request<{ tasks: Task[] }>(`/api/tasks${qs ? `?${qs}` : ''}`).then((r) => r.tasks);
  },
  createTask: (body: Partial<Task>) =>
    request<{ task: Task }>('/api/tasks', { method: 'POST', body: JSON.stringify(body) }).then((r) => r.task),
  updateTask: (id: number, body: Partial<Task>) =>
    request<{ task: Task }>(`/api/tasks/${id}`, { method: 'PUT', body: JSON.stringify(body) }).then((r) => r.task),
  toggleTask: (id: number) =>
    request<{ task: Task }>(`/api/tasks/${id}/toggle`, { method: 'POST' }).then((r) => r.task),
  deleteTask: (id: number) => request<{ ok: boolean }>(`/api/tasks/${id}`, { method: 'DELETE' }),

  // --- exams ---
  listExams: () => request<{ exams: Exam[] }>('/api/exams').then((r) => r.exams),
  createExam: (body: Partial<Exam>) =>
    request<{ exam: Exam }>('/api/exams', { method: 'POST', body: JSON.stringify(body) }).then((r) => r.exam),
  updateExam: (id: number, body: Partial<Exam>) =>
    request<{ exam: Exam }>(`/api/exams/${id}`, { method: 'PUT', body: JSON.stringify(body) }).then((r) => r.exam),
  deleteExam: (id: number) => request<{ ok: boolean }>(`/api/exams/${id}`, { method: 'DELETE' }),

  // --- stats & settings ---
  stats: () => request<Stats>('/api/stats'),
  settings: () => request<SettingsInfo>('/api/settings'),
  saveSettings: (body: Record<string, unknown>) =>
    request<SettingsInfo>('/api/settings', { method: 'PUT', body: JSON.stringify(body) }),
  testConnection: () =>
    request<ConnectionTest>('/api/settings/test', { method: 'POST', body: '{}' }),

  // --- AI (all requests go through the C++ backend) ---
  aiBreakdown: (body: { title: string; description: string; subject?: string; deadline?: string }) =>
    request<AiSteps>('/api/ai/breakdown', { method: 'POST', body: JSON.stringify(body) }),
  aiExplain: (body: { topic: string; subject?: string; level?: string }) =>
    request<{ text: string; topic: string; model: string }>('/api/ai/explain', {
      method: 'POST',
      body: JSON.stringify(body),
    }),
  aiQuizGenerate: (body: { topic: string; subject?: string; count: number }) =>
    request<{ quizId: string; topic: string; questions: QuizQuestion[] }>('/api/ai/quiz/generate', {
      method: 'POST',
      body: JSON.stringify(body),
    }),
  aiQuizCheck: (body: { quizId: string; questionId: number; answer: string }) =>
    request<{ verdict: 'correct' | 'partial' | 'wrong'; feedback: string; correctAnswer: string }>(
      '/api/ai/quiz/check',
      { method: 'POST', body: JSON.stringify(body) },
    ),
};