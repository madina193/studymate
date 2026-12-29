import { useEffect, useState } from 'react';
import { api } from '../api';
import type { ConnectionTest, SettingsInfo } from '../types';
import { errorMessage } from '../utils';

export default function SettingsPage() {
  const [info, setInfo] = useState<SettingsInfo | null>(null);
  const [apiBase, setApiBase] = useState('https://api.rout.my/v1');
  const [model, setModel] = useState('google/gemini-helium');
  const [apiKey, setApiKey] = useState('');
  const [timeoutMs, setTimeoutMs] = useState(60000);
  const [message, setMessage] = useState('');
  const [error, setError] = useState('');
  const [testing, setTesting] = useState(false);
  const [saving, setSaving] = useState(false);
  const [testResult, setTestResult] = useState<ConnectionTest | null>(null);

  const load = () => {
    api
      .settings()
      .then((s) => {
        setInfo(s);
        setApiBase(s.apiBase);
        setModel(s.model);
        setTimeoutMs(s.timeoutMs);
      })
      .catch((e) => setError(errorMessage(e)));
  };

  useEffect(load, []);

  const save = async () => {
    setSaving(true);
    setError('');
    setMessage('');
    try {
      const body: Record<string, unknown> = { apiBase, model, timeoutMs };
      if (apiKey.trim()) body.apiKey = apiKey.trim();
      const saved = await api.saveSettings(body);
      setInfo(saved);
      setApiKey('');
      setMessage('Настройки сохранены на сервере (файл data/settings.json).');
    } catch (e) {
      setError(errorMessage(e));
    } finally {
      setSaving(false);
    }
  };

  const testConnection = async () => {
    setTesting(true);
    setError('');
    setMessage('');
    setTestResult(null);
    try {
      const result = await api.testConnection();
      setTestResult(result);
    } catch (e) {
      setTestResult(null);
      setError(errorMessage(e));
    } finally {
      setTesting(false);
    }
  };

  return (
    <div>
      <div className="grid cols-2">
        <div className="card">
          <h3>Подключение к rout.my</h3>
          <div className="field">
            <label>Базовый URL API</label>
            <input value={apiBase} onChange={(e) => setApiBase(e.target.value)} />
          </div>
          <div className="field">
            <label>Модель</label>
            <input value={model} onChange={(e) => setModel(e.target.value)} />
          </div>
          <div className="field">
            <label>
              API-ключ {info?.hasApiKey ? `(${info.apiKeyMasked})` : '(не задан)'}
            </label>
            <input
              type="password"
              value={apiKey}
              placeholder="sk-… — оставьте пустым, чтобы не менять"
              onChange={(e) => setApiKey(e.target.value)}
            />
            <div className="muted small" style={{ marginTop: 6 }}>
              Ключ хранится только на сервере и не передаётся в браузер. Можно также задать переменную
              окружения ROUTMY_API_KEY или файл .env.
            </div>
          </div>
          <div className="field">
            <label>Таймаут запроса, мс</label>
            <input
              type="number"
              min={5000}
              max={300000}
              value={timeoutMs}
              onChange={(e) => setTimeoutMs(Number(e.target.value))}
            />
            <div className="muted small" style={{ marginTop: 6 }}>
              По умолчанию 120 000 мс. Если модель «думает» долго — увеличьте значение.
            </div>
          </div>
          <div className="row">
            <button className="btn-primary" disabled={saving} onClick={save}>
              Сохранить настройки
            </button>
            <button disabled={testing} onClick={testConnection}>
              {testing ? 'Проверяем…' : 'Проверить соединение с rout.my'}
            </button>
          </div>
          {message ? <div className="success-box">{message}</div> : null}
          {error ? <div className="error-box">{error}</div> : null}
          {testResult ? (
            <div className={testResult.ok ? 'success-box' : 'error-box'}>
              <b>{testResult.ok ? 'Соединение работает' : 'Ошибка соединения'}</b>
              <div>{testResult.message ?? testResult.error?.message}</div>
              {testResult.ok ? (
                <div className="small muted" style={{ marginTop: 6 }}>
                  Модель: {testResult.model} • базовый URL: {testResult.apiBase} • время ответа:{' '}
                  {Math.round(testResult.latencyMs ?? 0)} мс • ответ модели: «{testResult.reply}»
                </div>
              ) : null}
            </div>
          ) : null}
        </div>

        <div className="card">
          <h3>Откуда берутся значения</h3>
          <table>
            <thead>
              <tr>
                <th>Параметр</th>
                <th>Значение</th>
                <th>Источник</th>
              </tr>
            </thead>
            <tbody>
              <tr>
                <td>Базовый URL</td>
                <td>{info?.apiBase ?? '—'}</td>
                <td className="muted">{info?.sources?.apiBase ?? '—'}</td>
              </tr>
              <tr>
                <td>Модель</td>
                <td>{info?.model ?? '—'}</td>
                <td className="muted">{info?.sources?.model ?? '—'}</td>
              </tr>
              <tr>
                <td>API-ключ</td>
                <td>{info?.hasApiKey ? info.apiKeyMasked : 'не задан'}</td>
                <td className="muted">{info?.sources?.apiKey ?? '—'}</td>
              </tr>
              <tr>
                <td>Таймаут</td>
                <td>{info?.timeoutMs} мс</td>
                <td className="muted">{info?.sources?.timeoutMs ?? '—'}</td>
              </tr>
            </tbody>
          </table>
          <p className="muted small mt" style={{ lineHeight: 1.7 }}>
            Приоритет настроек: сохранённые в приложении (этот экран) → переменная окружения ROUTMY_API_KEY /
            ROUTMY_API_BASE / ROUTMY_MODEL → значения по умолчанию. Запросы к rout.my всегда идут через
            C++-бэкенд, поэтому ключ остаётся на сервере.
          </p>
        </div>
      </div>
    </div>
  );
}