import { useState } from 'react';
import { api } from '../api';
import type { QuizQuestion, Subject } from '../types';
import { addDays, errorMessage } from '../utils';

type Verdict = 'correct' | 'partial' | 'wrong';

interface CheckResult {
  verdict: Verdict;
  feedback: string;
  correctAnswer: string;
}

const verdictChip: Record<Verdict, { label: string; cls: string }> = {
  correct: { label: 'Верно', cls: 'green' },
  partial: { label: 'Частично', cls: 'yellow' },
  wrong: { label: 'Неверно', cls: 'red' },
};

export default function AssistantPage({
  subjects,
  onTasksChanged,
}: {
  subjects: Subject[];
  onTasksChanged: () => void;
}) {
  const [tab, setTab] = useState<'breakdown' | 'explain' | 'quiz'>('breakdown');
  const [error, setError] = useState('');
  const [busy, setBusy] = useState(false);

  // --- tool 1: breakdown ---
  const [title, setTitle] = useState('');
  const [description, setDescription] = useState('');
  const [deadline, setDeadline] = useState('');
  const [steps, setSteps] = useState<{ title: string; description: string; daysFromNow: number }[]>([]);
  const [stepsAdded, setStepsAdded] = useState(false);

  // --- tool 2: explain ---
  const [topic, setTopic] = useState('');
  const [level, setLevel] = useState('студент');
  const [explanation, setExplanation] = useState('');

  // --- tool 3: quiz ---
  const [quizTopic, setQuizTopic] = useState('');
  const [quizCount, setQuizCount] = useState(5);
  const [quizId, setQuizId] = useState('');
  const [questions, setQuestions] = useState<QuizQuestion[]>([]);
  const [answers, setAnswers] = useState<Record<number, string>>({});
  const [results, setResults] = useState<Record<number, CheckResult>>({});

  const run = async (fn: () => Promise<void>) => {
    setError('');
    setBusy(true);
    try {
      await fn();
    } catch (e) {
      setError(errorMessage(e));
    } finally {
      setBusy(false);
    }
  };

  const doBreakdown = () =>
    run(async () => {
      setStepsAdded(false);
      const res = await api.aiBreakdown({ title, description, deadline });
      setSteps(res.steps);
    });

  const addStepsAsTasks = () =>
    run(async () => {
      for (const step of steps) {
        await api.createTask({
          title: step.title,
          description: step.description,
          dueDate: addDays(Math.max(0, step.daysFromNow)),
        });
      }
      setStepsAdded(true);
      onTasksChanged();
    });

  const doExplain = () =>
    run(async () => {
      const res = await api.aiExplain({ topic, subject: '', level });
      setExplanation(res.text);
    });

  const doGenerateQuiz = () =>
    run(async () => {
      setResults({});
      setAnswers({});
      const res = await api.aiQuizGenerate({ topic: quizTopic, subject: '', count: quizCount });
      setQuizId(res.quizId);
      setQuestions(res.questions);
    });

  const checkAnswer = (questionId: number) =>
    run(async () => {
      const res = await api.aiQuizCheck({
        quizId,
        questionId,
        answer: answers[questionId] ?? '',
      });
      setResults((prev) => ({ ...prev, [questionId]: res }));
    });

  return (
    <div>
      <div className="row" style={{ marginBottom: 18 }}>
        <button className={tab === 'breakdown' ? 'btn-primary' : ''} onClick={() => setTab('breakdown')}>
          Разбить задачу на этапы
        </button>
        <button className={tab === 'explain' ? 'btn-primary' : ''} onClick={() => setTab('explain')}>
          Объяснить тему
        </button>
        <button className={tab === 'quiz' ? 'btn-primary' : ''} onClick={() => setTab('quiz')}>
          Вопросы для самопроверки
        </button>
      </div>

      {error ? <div className="error-box">{error}</div> : null}

      {tab === 'breakdown' ? (
        <div className="card ai-panel">
          <h3>Шаг 1. Назовите большую задачу</h3>
          <div className="field">
            <label>Задача</label>
            <input
              value={title}
              placeholder="Например: подготовить курсовую по физике"
              onChange={(e) => setTitle(e.target.value)}
            />
          </div>
          <div className="field">
            <label>Подробности (необязательно)</label>
            <textarea value={description} onChange={(e) => setDescription(e.target.value)} />
          </div>
          <div className="form-row">
            <div className="field">
              <label>Срок (необязательно)</label>
              <input type="date" value={deadline} onChange={(e) => setDeadline(e.target.value)} />
            </div>
            <div className="field">
              <label>Предмет</label>
              <select defaultValue="" onChange={() => undefined}>
                <option value="">Не указан</option>
                {subjects.map((s) => (
                  <option key={s.id} value={s.name}>
                    {s.name}
                  </option>
                ))}
              </select>
            </div>
          </div>
          <button className="btn-primary" disabled={busy || !title.trim()} onClick={doBreakdown}>
            Разбить на этапы
          </button>

          {steps.length > 0 ? (
            <div className="mt">
              <h3>План из {steps.length} этапов</h3>
              {steps.map((s, i) => (
                <div className="step-row" key={i}>
                  <div className="step-num">{i + 1}</div>
                  <div>
                    <b>{s.title}</b>
                    {s.description ? <div className="muted small">{s.description}</div> : null}
                    <div className="muted small">Старт: через {Math.max(0, s.daysFromNow)} дн.</div>
                  </div>
                </div>
              ))}
              <button className="btn-primary" onClick={addStepsAsTasks} disabled={stepsAdded || busy}>
                {stepsAdded ? 'Этапы добавлены ✓' : 'Добавить этапы в задачи'}
              </button>
            </div>
          ) : null}
        </div>
      ) : null}

      {tab === 'explain' ? (
        <div className="card ai-panel">
          <h3>Объяснение сложной темы</h3>
          <div className="form-row">
            <div className="field">
              <label>Тема</label>
              <input
                value={topic}
                placeholder="Например: интегралы Римана"
                onChange={(e) => setTopic(e.target.value)}
              />
            </div>
            <div className="field">
              <label>Уровень объяснения</label>
              <select value={level} onChange={(e) => setLevel(e.target.value)}>
                <option value="студент 1 курса">Студент 1 курса</option>
                <option value="старшекурсник">Старшекурсник</option>
                <option value="школьник">Школьник</option>
                <option value="эксперт">Эксперт</option>
              </select>
            </div>
            <div className="field">
              <label>Предмет</label>
              <select defaultValue="">
                <option value="">Не указан</option>
                {subjects.map((s) => (
                  <option key={s.id} value={s.name}>
                    {s.name}
                  </option>
                ))}
              </select>
            </div>
          </div>
          <button className="btn-primary" disabled={busy || !topic.trim()} onClick={doExplain}>
            Объяснить тему
          </button>
          {explanation ? <div className="ai-answer">{explanation}</div> : null}
        </div>
      ) : null}

      {tab === 'quiz' ? (
        <div className="card ai-panel">
          <h3>Самопроверка по теме</h3>
          <div className="form-row">
            <div className="field">
              <label>Тема</label>
              <input
                value={quizTopic}
                placeholder="Например: производные и дифференциалы"
                onChange={(e) => setQuizTopic(e.target.value)}
              />
            </div>
            <div className="field">
              <label>Количество вопросов</label>
              <input
                type="number"
                min={2}
                max={10}
                value={quizCount}
                onChange={(e) => setQuizCount(Number(e.target.value))}
              />
            </div>
          </div>
          <button className="btn-primary" disabled={busy || !quizTopic.trim()} onClick={doGenerateQuiz}>
            Сгенерировать вопросы
          </button>

          <div className="mt">
            {questions.map((q) => {
              const result = results[q.id];
              return (
                <div className="step-row" key={q.id} style={{ flexDirection: 'column', alignItems: 'stretch' }}>
                  <b>
                    {q.id}. {q.question}
                  </b>
                  {q.hint ? <div className="muted small">Подсказка: {q.hint}</div> : null}
                  <textarea
                    placeholder="Ваш ответ…"
                    value={answers[q.id] ?? ''}
                    onChange={(e) => setAnswers({ ...answers, [q.id]: e.target.value })}
                    style={{ minHeight: 60, marginTop: 8 }}
                  />
                  <div className="row spread mt">
                    <button
                      className="btn-small"
                      disabled={busy || !(answers[q.id] ?? '').trim()}
                      onClick={() => checkAnswer(q.id)}
                    >
                      Проверить ответ
                    </button>
                    {result ? (
                      <span className={`chip ${verdictChip[result.verdict].cls}`}>
                        {verdictChip[result.verdict].label}
                      </span>
                    ) : null}
                  </div>
                  {result ? (
                    <div className="mt">
                      <div className="muted small">{result.feedback}</div>
                      <div className="small mt">
                        <b>Эталонный ответ:</b> {result.correctAnswer}
                      </div>
                    </div>
                  ) : null}
                </div>
              );
            })}
          </div>
        </div>
      ) : null}
    </div>
  );
}