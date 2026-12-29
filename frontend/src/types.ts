export type Priority = 'low' | 'medium' | 'high';
export type TaskStatus = 'todo' | 'in_progress' | 'done';
export type ExamKind = 'exam' | 'test' | 'deadline' | 'project';

export interface Subject {
  id: number;
  name: string;
  color: string;
  description: string;
}

export interface Task {
  id: number;
  subjectId: number;
  title: string;
  description: string;
  dueDate: string;
  priority: Priority;
  status: TaskStatus;
  createdAt: string;
  completedAt: string | null;
}

export interface Exam {
  id: number;
  subjectId: number;
  title: string;
  date: string;
  kind: ExamKind;
  notes: string;
}

export interface DeadlineItem {
  id: number;
  title: string;
  date: string;
  kind: ExamKind;
  subjectId: number;
  subject: string;
  color: string;
  daysLeft: number;
}

export interface OverdueTask {
  id: number;
  title: string;
  dueDate: string;
  daysOverdue: number;
  priority: Priority;
  subjectId: number;
  subject: string;
}

export interface SubjectStat {
  subjectId: number;
  name: string;
  color: string;
  total: number;
  done: number;
  overdue: number;
  rate: number;
}

export interface Stats {
  totals: {
    tasks: number;
    done: number;
    inProgress: number;
    overdue: number;
    completionRate: number;
  };
  statusBreakdown: { todo: number; in_progress: number; done: number };
  priorityBreakdown: { low: number; medium: number; high: number };
  bySubject: SubjectStat[];
  doneLast14Days: { date: string; done: number }[];
  upcomingDeadlines: DeadlineItem[];
  overdueTasks: OverdueTask[];
  nearestDeadline: DeadlineItem | null;
}

export interface SettingsInfo {
  apiBase: string;
  model: string;
  hasApiKey: boolean;
  apiKeyMasked: string;
  timeoutMs: number;
  sources: Record<string, string>;
}

export interface ConnectionTest {
  ok: boolean;
  message: string;
  model?: string;
  apiBase?: string;
  latencyMs?: number;
  reply?: string;
  error?: { code: string; message: string };
}

export interface QuizQuestion {
  id: number;
  question: string;
  hint: string;
}

export interface AiSteps {
  steps: { title: string; description: string; daysFromNow: number }[];
}