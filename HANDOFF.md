# Werkdisplay "Bliep" – overdracht

Een Waveshare-AMOLED-bordje op het bureau dat laat zien:
- wat mijn **Claude Code**-sessies doen (bezig / wacht op mij / klaar),
- mijn **Claude-usage** (5-uursvenster en week),
- **GitLab**-gebeurtenissen over mijn eigen werk (MR goedgekeurd, wijzigingen gevraagd, pipeline gefaald),
- een figuurtje, **Bliep**, dat meeleeft en zich vermaakt als er een tijd niets gebeurt.

Het visuele ontwerp is klaar (zie `design/`). Jouw taak: het bouwen.

Ontwerpcanvas (alleen ter referentie, de bronbestanden staan in `design/screens/`):
https://claude.ai/artifact/3N7jt3krLGqnqDm8N1EC5n

---

## 0. Eerst checken met de gebruiker

Vraag dit voordat je begint, want het bepaalt de keuzes:
1. **Exact bordmodel.** Vierkant scherm met afgeronde hoeken; waarschijnlijk **ESP32-S3-Touch-AMOLED-2.16** (480×480, driver CO5300, touch CST9220). Laat de gebruiker de tekst op de print checken.
2. **GitLab**: gitlab.com of een eigen installatie (URL)? Welke versie? Gebruikersnaam?
3. **Waar draait de bridge** (zie 1)? Werklaptop, Raspberry Pi, server? Kan het bordje die via wifi bereiken (bedrijfswifi blokkeert soms apparaat-naar-apparaat verkeer)?
4. **Werktijden** (voor slaapstand) en tijdzone (Europe/Amsterdam).

---

## 1. Architectuur

```
Claude Code ── hooks + statusline ──┐
                                    ├──► bridge (Python) ──► GET /state ──► ESP32 (LVGL)
GitLab API  ◄── polling elke 45 s ──┘                       ◄── POST /ack (tik op scherm)
```

- **bridge/** – klein Python-programma (FastAPI of Flask), geen database nodig (state in geheugen + JSON-bestand voor herstart).
  - Bewaart tokens (`.env`); **er staat nooit een token op het bordje**.
  - Combineert alles tot één JSON op `GET /state`.
  - Houdt bij welke gebeurtenissen al gezien zijn, zodat het scherm alleen nieuwe dingen laat zien.
- **claude-hooks/** – shellscripts + een stukje `settings.json` voor Claude Code.
- **firmware/** – ESP-IDF + LVGL 9, op basis van Waveshare's BSP/voorbeelden voor dit bord. Pollt `/state` elke 3–5 s.

Houd elk deel los testbaar: de firmware moet ook tegen een mock-`/state` werken.

### `/state` (voorstel, mag je verfijnen)

```json
{
  "now": "2026-12-08T13:09:00+01:00",
  "claude": {
    "sessions": [
      {"id": "abc", "project": "api-refactor", "status": "waiting", "detail": "wil een commando uitvoeren", "since": "..."}
    ],
    "usage": {"five_hour": {"pct": 86, "resets_at": 1765200000}, "seven_day": {"pct": 41, "resets_at": 1765500000}}
  },
  "gitlab": {
    "events": [
      {"id": "mr-482-approved", "kind": "mr_approved", "title": "!482 Caching voor zoekresultaten", "detail": "2/2 approvals", "at": "..."},
      {"id": "pipe-18342", "kind": "pipeline_failed", "title": "main · job unit-tests", "detail": "stage test", "at": "..."}
    ],
    "summary": {"my_open_mrs": 2, "approved": 1, "pipelines_ok": true}
  },
  "weather": {"temp": 7, "min": 3, "max": 8, "precip_pct": 20, "wind_bft": 3, "text": "half bewolkt", "icon": "wi-day-cloudy"},
  "quiet_since": "2026-12-08T13:02:00+01:00",
  "screen": {"name": "pipeline_failed", "event_id": "pipe-18342", "mood": "failed"}
}
```

`claude.sessions[].status`: `working` | `waiting` | `done`. Elke sessie heeft ook `client` (klantnaam) en `agents: [{"name": "hoofdagent"|<subagent_type>, "model": "Opus 5.5", "tokens": 48200, "running": true}]`. De bridge kiest het scherm (`screen`); de firmware rendert alleen. Zo blijft de logica in Python, waar het makkelijk te testen is.

---

## 2. Claude Code koppelen

### Hooks (status per sessie)
In `~/.claude/settings.json` (of de projectsettings) hooks die een script aanroepen dat de JSON van stdin (o.a. `session_id`, `cwd`, `hook_event_name`) doorstuurt naar `POST /claude/event` van de bridge:

| Hook-event | Status |
|---|---|
| `UserPromptSubmit` | `working` |
| `Notification` | `waiting` (toestemming of input nodig) |
| `Stop` | `done` |
| `SessionEnd` | sessie verwijderen |

Projectnaam = laatste deel van `cwd`. **Klantnaam**: via een mapping in de bridge-config (`clients.yaml`: pad- of repo-patroon → klantnaam, bijv. op GitLab-groep); onbekend → projectnaam.

**Agents, model en tokens per sessie** (voor het sessiescherm): de hook-invoer bevat `transcript_path`. De bridge leest dat JSONL-transcript (en de transcripts van subagents) incrementeel en telt per agent het `usage`-blok van elk assistant-bericht op (input + output + cache) en noteert het `model`. Subagent start/einde: `PreToolUse`/`PostToolUse` op de subagent-tool en `SubagentStop`. Controleer de exacte velden en bestandslocaties in de docs; het transcriptformaat is niet officieel stabiel, dus parse defensief. Het script moet **snel** terugkeren en nooit falen (curl met korte timeout, `|| true`), zodat Claude Code er geen last van heeft.
Controleer de actuele hook-namen en invoervelden in de docs: https://code.claude.com/docs/en/hooks

### Statusline (usage)
Het statusline-script krijgt JSON op stdin met `rate_limits.five_hour.used_percentage`, `rate_limits.five_hour.resets_at` en hetzelfde voor `seven_day`. Stuur die door naar `POST /claude/usage` (op de achtergrond, niet blokkerend) en print daarnaast gewoon een normale statusregel.
Let op: `rate_limits` bestaat alleen voor Pro/Max/Ultra en pas na het eerste antwoord in een sessie; elk venster kan ontbreken. De bridge bewaart de laatst bekende waarde.
Docs: https://code.claude.com/docs/en/statusline

Lever een `install.sh` dat de scripts plaatst en de settings **samenvoegt** (bestaande hooks/statusline van de gebruiker niet overschrijven; toon een diff en vraag bevestiging).

---

## 3. GitLab koppelen

Personal access token met scope `read_api`. Poll elke ~45 s. Alleen gebeurtenissen over **mijn eigen** werk:

- **Mijn open MR's**: `GET /api/v4/merge_requests?scope=created_by_me&state=opened`
- **Approvals per MR**: `GET /api/v4/projects/:id/merge_requests/:iid/approvals` → nieuw `mr_approved` als het aantal stijgt of de MR volledig goedgekeurd is.
- **Wijzigingen gevraagd**: `GET /api/v4/projects/:id/merge_requests/:iid/reviewers` → reviewer-state `requested_changes` (nieuwere GitLab-versies). Bij oudere versies: nieuwe niet-systeem-notes van anderen tellen (`.../notes`). Controleer wat de GitLab-instantie van de gebruiker ondersteunt.
- **Gefaalde pipelines**: per project waarin ik MR's heb (plus een configureerbare lijst): `GET /api/v4/projects/:id/pipelines?username=<ik>&status=failed&updated_after=<laatste poll>`. Met de job: `.../pipelines/:id/jobs?scope[]=failed`.
- Optioneel als goedkope aanvulling: `GET /api/v4/todos` (action `build_failed`, `review_submitted`, …).

Respecteer rate limits, cache project-ID's, en log fouten zonder te crashen. Toon op het scherm een klein "GitLab offline"-label als polling faalt.

---

## 4. Welk scherm wanneer (prioriteit, hoog → laag)

Meldingen (tijdelijk, **volle kleur**, inkt = donkere tekst/gezicht op de kleur):

| Scherm | Achtergrond | Inkt | Mood |
|---|---|---|---|
| `pipeline_failed` | `#FF4B4B` | `#1A0505` | `failed` |
| `mr_changes_requested` | `#FF9238` | `#1F0E00` | `worried` |
| `claude_waiting` | `#FFD03A` | `#1E1600` | `waiting` |
| `mr_approved` | `#3DDC84` | `#04210F` | `party` |
| `claude_done` | `#6EC8FF` | `#04172A` | `happy` |

Meldingen tonen **weinig tekst, groot**: kop + 1–2 regels. "Claude wacht op jou" toont alleen de wachtende sessies: klantnaam groot + sessienaam klein.

Daarna (zwarte dashboards):
6. `usage` als 5-uurs of week ≥ 80 % (mood `sweat`) – horizontale balken met markering op 80 %
7. `overview` – klok, weer, tegels (Claude / MR's / pipelines) en een Bliep-tegel waarvan het gezicht meebeweegt met wat er draait: `working` als er sessies bezig zijn, `waiting` als iets op jou wacht, `idle` als het rustig is, `worried`/`failed` bij open problemen
8. `sessions` – lopende Claude Code-sessies met per sessie de agents, hun model en tokens (actieve agents gekleurd, afgeronde grijs)
9. `rest` – rustscherm met klok, en `bored` – grote Bliep met de tijd erachter (zie onder)

**Swipe** links/rechts wisselt tussen overview ↔ sessions ↔ usage. Usage staat niet op het overzicht.

- Een melding blijft staan tot de gebruiker **tikt** (`POST /ack {event_id}`) of tot de oorzaak weg is (pipeline weer groen, Claude weer bezig). Onderaan een voortgangsbalkje.
- `claude_done` en `mr_approved` verdwijnen na 2 minuten vanzelf (balkje loopt af).

### Rustschermen (`rest` en `bored`)
- `rest` (klok groot, Bliep klein rechtsonder) verschijnt als er **10 min niets speelt**: geen Claude Code-sessie `working`/`waiting`, geen open meldingen, geen verandering in `/state`.
- Verdwijnt **direct** bij activiteit (nieuwe melding, sessie start, tik op het scherm → overzicht).
- Inhoud: grote klok, datum, weer in één regel, "stil sinds", en Bliep rechtsonder die zich vermaakt.
- `bored` (Bliep groot in beeld, de tijd groot en gedempt erachter) verschijnt na **30 min** zonder activiteit; daarna wisselen `rest` en `bored` elke 5 min (ook goed tegen inbranden).
- Referentie: `design/screens/Rustscherm.dc.html` en `Verveeld.dc.html`.
- Bliep doet elke 20–40 s (willekeurig) een act:
  - **Rondkijken**: idle → lookLeft → lookRight → blink → idle (≈ 0,9 s per stap, ±12 px mee)
  - **Fluiten**: whistle, wiebelen ±5° en 6 px op/neer
  - **Stuiteren**: happy, sprongen van 40 en 22 px, veerkrachtige easing
  - **Indutten**: yawn (licht groter) → blink → sleep
- Hele inhoud verschuift elke ~5 s 1–3 px (inbrandbescherming), lage helderheid.
- Buiten werktijd: Bliep `sleep`, scherm (bijna) uit.
- Ook in andere schermen knippert Bliep af en toe (elke 4–8 s).

Referentie-implementatie van de timing: `steps()` in die bestanden.

---

## 5. Visueel ontwerp

Bronnen in `design/screens/*.dc.html` (HTML met inline styles: maten, kleuren en teksten staan erin). Gezichten als losse SVG in `design/faces/` (wit op zwart, viewBox 200×200).

- Scherm 480×480, hoeken afgerond: ~20–24 px marge.
- **Fonts**: **Aldrich** voor grote teksten (tijd, koppen, cijfers, percentages) en **Andika** (400/700) voor alle overige tekst. Labels: Andika 11 px bold, hoofdletters, letter-spacing ~1,3 px. Genereer LVGL-fonts alleen in de gebruikte maten (Aldrich 15, 20, 22, 36, 38, 40, 46, 52, 112; Andika 11–20) met de benodigde tekens (incl. ° · ë é ’ %).
- **Dashboard-stijl** (zwarte schermen): tegels `#0E0F12`, rand `#1D2026`, radius 18; labels `#8A8F98`; waarden wit; secundair `#C9CDD3`.
- **Statusbalk** bovenaan op elk scherm: links context (datum/scherm), rechts wifi-icoon + **batterij-icoon met percentage** (vulling groen, onder 20 % rood `#FF4B4B`, tijdens laden een bliksem of puls). Lees de batterij via de PMU van het bord (AXP2101 op de meeste van deze Waveshare-bordjes; controleer).
- **Weer** (overzicht + rustscherm): temperatuur, min/max, neerslagkans, wind (Beaufort), icoon. Bron: bijv. Open-Meteo (geen API-key), opgehaald door de **bridge** (elke 15 min), locatie in `.env`. Iconen: **Weather Icons** van Erik Flowers (https://erikflowers.github.io/weather-icons/), SIL OFL 1.1 – zet de licentie in de repo. Maak een mapping van WMO-weercode (+ dag/nacht) naar icoonnaam; in de bridge, zodat `/state` alleen `"icon": "wi-day-cloudy"` levert. In LVGL: de TTF met `lv_font_conv` omzetten met alleen de gebruikte glyphs, of de SVG's als afbeeldingen.
- **Bliep** is één kleur (`color`) plus de achtergrondkleur (`bg`) voor glimlichtjes in de ogen en de tong. Op zwart: color per mood (zie Main-artboard), bg `#000`. Op meldingen: color = inkt, bg = meldingskleur. Kies in LVGL:
  - (aanbevolen) per mood twee alpha-lagen exporteren (vorm + "uitsparingen") en recoloren, of
  - tekenen met LVGL-primitieven op een `lv_canvas` (coördinaten staan in de SVG's).
  Overgang tussen moods: korte squash/fade (≤ 150 ms).
- Melding "pipeline gefaald" heeft een schuine waarschuwingstape; "MR goedgekeurd" confetti (kan geanimeerd vallen).

**Inbranden (AMOLED)**: zo veel mogelijk zwart op dashboards, statische elementen af en toe 1–2 px verschuiven, dimmen in rust.

---

## 6. Volgorde van werken

1. `bridge/` met mock-data en `GET /state`, plus tests voor de prioriteitslogica.
2. `firmware/`: bord aan de praat met de Waveshare-voorbeelden, dan overzichtsscherm + één Bliep-mood tegen de mock.
3. Alle schermen en moods; tik/swipe.
4. Claude Code hooks + statusline + `install.sh`.
5. GitLab-polling.
6. Weer, batterij, rustscherm met idle-animaties, dimmen, werktijden, inbrandbescherming.

Na elke stap: laten zien wat werkt, en de gebruiker laten testen voordat je verdergaat.

## 7. Afspraken
- Geheimen alleen in `.env` (in `.gitignore`); voorbeeld in `.env.example`.
- Wifi-gegevens en bridge-URL via `menuconfig`/`sdkconfig.defaults`, niet hardcoded.
- README per map met hoe je het start/flasht.
