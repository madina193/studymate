# StudyMate — статус на 25.12.2026

## 1. Что готово и работает

### Структура проекта
```
├── backend/                  # C++17 (cpp-httplib 0.72 + nlohmann/json 3.12, single-header)
│   ├── CMakeLists.txt
│   ├── third_party/httplib.h, json.hpp
│   └── src/
│       ├── main.cpp            # запуск сервера, раздача frontend/dist
│       ├── config.hpp/.cpp     # .env + env-переменные + data/settings.json (приоритет: UI > env > default)
│       ├── store.hpp/.cpp      # CRUD предметов/задач/экзаменов, data/store.json (автосоздание)
│       ├── stats.hpp/.cpp      # статистика кодом: % выполнения, просрочки, дедлайны, графики
│       ├── http_client.hpp/.cpp# WinHTTP (+ прокси HTTP(S)_PROXY/NO_PROXY), fallback curl
│       ├── ai.hpp/.cpp         # клиент rout.my, промпты, сессии квиза
│       └── api.hpp/.cpp        # REST /api/*, CORS, обработка ошибок
├── frontend/                 # React 18 + TypeScript + Vite
│   └── src/ (6 страниц: Dashboard, Tasks, Deadlines, Subjects, Assistant, Settings)
├── .env.example              # шаблон ключа (без секретов)
├── .gitignore
└── README.md                 # архитектура, API-справочник, запуск
```

### Проверено и работает
- CRUD предметов, задач, экзаменов/дедлайнов (REST API), фильтры по предмету/статусу/поиску.
- Отметка выполнения (`/api/tasks/:id/toggle`), статистика (`/api/stats`): проценты, просроченные,
  ближайшие дедлайны, прогресс по предметам, график за 14 дней — всё считается C++-кодом.
- UI: 6 страниц, дашборд с карточками/графиками (SVG/CSS), сборка `npm run build` без ошибок TS.
- Бэкенд собирается (MinGW g++ 15, CMake + Ninja) и запускается, отдаёт и API, и статику.
- Интеграция rout.my РАБОТАЕТ (проверено живьём):
  - `POST /api/settings/test` — «Проверить соединение» (latency, reply модели);
  - `POST /api/ai/breakdown` — разбивка задачи на этапы (JSON со steps);
  - `POST /api/ai/explain` — объяснение темы (полный текст);
  - `POST /api/ai/quiz/generate` + `/api/ai/quiz/check` — вопросы и проверка ответа
    (вердикт correct/partial/wrong + feedback + эталонный ответ).
- Ключ хранится ТОЛЬКО на сервере (env / .env / data/settings.json через UI), маскируется в API.
- Понятные ошибки: 401 → «ключ отклонён», 404 → «проверьте URL/модель», 429, таймаут, сеть, пустой ответ.

## 2. На чём остановились (нерешённая проблема)

**Тема: нестабильная потоковая (SSE) передача ответа модели — обрыв тела ответа.**

Симптомы:
- `POST /api/ai/quiz/generate` периодически падает с «не удалось разобрать в список вопросов»,
  хотя модель возвращает корректный JSON. Дамп `data/debug_last_ai_response.txt` показал:
  JSON **обрывается на середине** (`...,"answer` без продолжения, длина ~1154 байта).
- Ранее также наблюдались: `body_len=0` при HTTP 200 (пустое тело) и
  `json.exception.type_error.316 incomplete UTF-8 string` (обрезка посреди мультибайта).

Причина: тело SSE-ответа обрезается на приёме (WinHTTP/прокси `HTTP(S)_PROXY=127.0.0.1:10809`),
а код принимал неполный ответ за валидный.

Что уже сделано в этом направлении (в `http_client.cpp` / `ai.cpp`):
1. Цикл чтения переписан: ошибка `WinHttpReadData` теперь = сетевая ошибка (а не тихий EOF);
   сравнение `Content-Length` с фактом → «ответ обрезан» (transport error).
2. `ai.cpp`: если в теле есть `data:` (SSE), но нет маркера `[DONE]` → ошибка «поток оборван».
3. `sanitizeUtf8()` — удаление недописанных мультибайтовых последовательностей;
   `sanitizeJsonText()` — экранирование управляющих символов внутри JSON-строк.
4. `extractJson()` — поиск сбалансированного JSON-объекта/массива (вместо поиска последней скобки).
5. Однократный автоматический повтор запроса (`chat()`) при timeout/network/bad_response/empty_response.

Что осталось доделать:
- [ ] Проверить, устранили ли правки (1)+(2) обрывы на длинных ответах (quiz/generate —
      самый нагруженный запрос: ~1.5–3 КБ текста в потоке). Нужно прогнать 3–5 раз подряд.
- [ ] Если обрывы сохраняются — рассмотреть отказ от `stream:true` для длинных запросов
      (не-SSE режим), либо `WINHTTP_OPTION_HTTP_VERSION` / отключение прокси для теста
      (`unset HTTPS_PROXY` — curl без прокси работал стабильнее).
- [ ] Опционально: автоматический ретрай с откатом на не-потоковый запрос при `empty_response`.
- [ ] Убрать отладочный дамп `data/debug_last_ai_response.txt` перед публикацией (или оставить —
      он полезен для защиты, показывает диагностику).

## 3. Как запустить

```powershell
# 1. Бэкенд
cmake -S backend -B backend/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build backend/build -j 4
.\backend\build\studymate-backend.exe     # http://127.0.0.1:8080

# 2. Ключ rout.my (любой из способов)
Copy-Item .env.example .env              # и вписать ROUTMY_API_KEY=sk-...
# или: $env:ROUTMY_API_KEY = "sk-..."
# или: экран «Настройки» в приложении → Сохранить (data/settings.json)

# 3. Фронтенд (дев-режим)
cd frontend
npm.cmd install                          # npm.cmd, т.к. npm.ps1 блокируется политикой
npm.cmd run dev                          # http://localhost:5173 (прокси /api → :8080)

# Продакшн (один сервер):
cd frontend; npm.cmd run build           # бэкенд сам отдаёт frontend/dist на :8080
```

Проверка API: `curl http://127.0.0.1:8080/api/health`

Особенности окружения:
- PowerShell: JSON в запросах curl.exe передавать через `--data-binary @file` (инлайн-квотирование ломается).
- `npm.cmd`, а не `npm` (политика выполнения блокирует npm.ps1).
- Система использует прокси (`HTTPS_PROXY`), бэкенд его учитывает.

## 4. Полезные артефакты для отладки
- `data/store.json` — данные; `data/settings.json` — настройки API (не коммитить).
- `data/debug_last_ai_response.txt` — последний нераспознанный ответ модели.
- `C:\Users\user\AppData\Local\Temp\opencode\sm-*.json` — тестовые payload-файлы.