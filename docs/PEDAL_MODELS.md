# VibeFX — модели педалей по реальным устройствам

Статус: план, 2026-12-09. Макет арт-стиля: [pedal-style/mockup.html](pedal-style/mockup.html).

## 1. Как устроена педаль в плагине

Каждая педаль = **движок DSP** + **параметры (карта ручек)** + **лицевая панель (FaceSpec)**.

- **Движки общие.** 50+ педалей сводятся примерно к 20 движкам (см. §3). Например, режим Spring у
  Holy Grail, RV-6, HOF2 и M300 — один движок пружины с разными настройками дисперсии, демпфирования и драйва.
  Так модели звучат по-разному, а код не дублируется.
- **FaceSpec — данные, а не картинки.** Корпус (тип, цвет, отделка), ручки (стиль, колпачок, подпись,
  позиция), тумблеры, LED, дисплеи, фейдеры, футсвичи описываются данными и рисуются вектором
  (`juce::Path`), с кешированием в изображение под текущий масштаб. Плюсы: резкость на любом DPI, без
  сотен PNG, новую педаль добавляют описанием, а не рисованием.
- **Две проекции.** Плитка в цепочке = мини-силуэт педали (цвет + форма корпуса + ручки, читается на
  48–64 px). Инспектор = полноразмерная лицевая панель, ручки на ней — рабочие контролы.
- **Стиль** (как Helix Native / AmpliTube): чистые контуры 1.5–2 px, плоская заливка с одним мягким
  градиентом-бликом сверху, лёгкая тень корпуса, металл и пластик обозначены стилизованно, без
  фототекстур. Подписи ручек всегда читаемые: ≥ 10 px, контраст ≥ 4.5:1 с корпусом, при плохом контрасте
  подпись идёт на плашку.

### Имена и логотипы (требует решения)

Рекомендация, как у Line 6 Helix: у модели своё имя (например «Grail Verb» → лучше нейтральное),
на корпусе **нет логотипов и фирменных шрифтов** производителей, узнаваемость даёт форма корпуса,
цвет и раскладка контролов. В описании модели — строка *«Основано на: Boss DD-3»* и общий дисклеймер,
что товарные знаки принадлежат владельцам и не означают одобрения. Копировать логотипы и названия на
корпус в коммерческом плагине — риск претензий по товарным знакам; AmpliTube делает так только по лицензии.

## 2. Каталог

Обозначения сложности: **S** — простая (1 режим, 2–4 ручки), **M** — несколько режимов,
**L** — большой мультиэффект / экспериментальный движок. «Проверить» = раскладку и режимы сверить по
мануалу и фото перед отрисовкой.

### Реверберация

| Устройство | Корпус / вид | Движки | Слож. |
|---|---|---|---|
| EHX Holy Grail (Nano) | серебристый Nano, красная графика, 1 ручка + 3-поз. тумблер | Spring, Hall, «Flerb» (флэнджер-реверб) | S |
| TC Hall of Fame 2 | компакт TC, ручки Decay/Tone/Level, тумблер режимов, MASH-футсвич | Spring, Hall, Room, Church, Plate, Lo-Fi, Mod, Tile, Shimmer + TonePrint-пресеты | M |
| Boss RV-6 | синий компакт Boss | Hall, Room, Plate, Spring, Mod, Dynamic, Shimmer, +Delay | M |
| Mr. Black Eterna Gold Modified | 1590B, золото | Shimmer-реверб с модификациями | S–M, проверить |
| Catalinbread Topanga | 1590B, ламповая пружина 6G15 | Spring (ламповый драйв + бак) | S |
| DigiTech Polara | компакт DigiTech | Room, Hall, Plate, Spring, Reverse, Modulated, Halo (+тейл-спилловер) | M |
| EQD Afterneath | 1590BB, худ. роспись | «Drag»-облако коротких задержек + диффузия | M |
| MXR Reverb M300 | компакт MXR | Room, Spring, Plate, Mod, Epic, Pad | M |
| CTC Splash Mk3 | проверить | проверить режимы | M |
| Native Audio Sweet Pine (Dream Navigator) | 2 футсвича | стерео-реверб + микролупер (окт. ±1, Infinite) | L |
| Cosmodio Horoscope | стерео, пресеты, тап | Diffuse-режим (реверб) — общий движок с дилеем | L |
| Chase Bliss × Goodhertz Lossy | Chase Bliss, DIP-свитчи | спектральная «кодек-деградация» (MDCT), packet loss, freeze | L |
| Normal Devices «Whether» | **не нашёл такого устройства** | у Normal Devices находится только Decay Cascade (реверб + дисторшн) — уточнить | ? |

### Дилеи

| Устройство | Корпус / вид | Движки | Слож. |
|---|---|---|---|
| Boss DD-3 | белый компакт, 4 ручки | Digital (12-бит характер, режимы S/M/L/Hold) | S |
| Boss DM-2W | красный Waza | BBD (MN3205), Standard / Custom | S |
| Boss DD-20 | Twin, дисплей | 11 режимов (Standard, Analog, Tape, Reverse, Smooth, Dual, Pan, Warp, Twist, SOS …) | M |
| Boss RE-20 | Twin, зелёный | лента RE-201: 3 головки, wow/flutter, сатурация, + пружина | M |
| DOD Rubberneck | DOD | аналоговый BBD, кнопка Rubberneck (питч-спад/разгон), gain, мод | M |
| Eventide TimeFactor | чёрный big box, дисплей, 3 футсвича | Digital, Vintage, Tape, Mod, Ducked, Band, Filter Pong, MultiTap, Reverse, + лупер | L |
| Chase Bliss × EAE Big Time | Automatone: 6 моторных фейдеров, 5 кнопок | гибрид «рэковый эхо 80-х»: HiFi / Focus / Warm / Analog, Motion, Scale | L |
| Cosmodio Horoscope | см. реверб | Precise-режим: эхо-секвенсор (Blend, Feedback, Time Div, Constellation, Sequence, Step Rate, Drift) | L |

### Модуляция

Линейка Boss Pitch/Modulation (сверить актуальный список с boss.info перед отрисовкой):

| Модель | Движок | Слож. |
|---|---|---|
| BF-3 Flanger | BBD-флэнджер, Gate/Pan/Momentary | S |
| CE-2W Chorus | BBD-хорус CE-1/CE-2, режимы Std / CE-1 chorus / CE-1 vibrato | S |
| CE-5 Chorus Ensemble | хорус + 2-полосный фильтр | S |
| CH-1 Super Chorus | стерео-хорус с EQ | S |
| DC-2W Dimension C | 4 кнопки Dimension + Custom | S |
| MD-200 / MD-500 | 12 / 28 типов модуляции (используют общие движки ниже) | L |
| MO-2 Multi Overtone | полифонические обертоны | M |
| OC-5 Octave | полифоническая октава -1/-2/+1 | M |
| PH-3 Phase Shifter | 4/8/10/12 ступеней, Rise/Fall, Step | S |
| PS-6 Harmonist | Harmony, Pitch Shift, Detune, S-Bend | M |
| RT-2 Rotary Ensemble | роторный кабинет (общий с Rotary) | M |
| TR-2 Tremolo | оптический тремоло, Rate/Wave/Depth | S |
| VB-2W Vibrato | BBD-вибрато, Rise Time, Latch/Unlatch | S |
| XS-1 / XS-100 | полифонический питч-шифтер / многоголосый | L |

Остальные:

| Устройство | Движки | Слож. |
|---|---|---|
| Strymon Mobius | 12 машин: Chorus, Flanger, Rotary, Vibe, Phaser, Filter, Formant, Vintage Trem, Pattern Trem, AutoSwell, Destroyer, Quadrature | L |
| EHX Mod 11 | 11 эффектов (хорус, флэнджер, фейзер, тремоло, вибрато, ринг-мод, фильтр и т.д.) — проверить список | M |
| Empress Zoia | модульная среда — целиком не моделируется; предлагаю 4–6 фиксированных «патчей» как отдельные модели или отложить | L |
| UAFX Astra | хорусы / флэнджеры / тремоло по классике — проверить состав машин | M |
| Walrus Mako M1 | Chorus, Phaser, Tremolo, Vibrato, Filter — проверить | M |
| EQD Rainbow Machine | полифонический питч-шифтер с «Magic» (питч в фидбеке) и Tracking | L |
| Asheville Music Tools ACV-1 | BBD MN3007 1024 ступ., хорус/вибрато/флэнджер/комб, tilt-тон ADG-1 | M |
| Intrepid Audio Crossflow | стерео-тремоло, 9 волн + random, sync, буст +10 dB | M |
| EHX Adrian Belew Echoflanger | эхо + флэнджер + фильтр, режим Slice — проверить раскладку | M |
| Chase Bliss Generation Loss MKII | VHS / кассета: wow/flutter, сатурация, hiss, dropouts, фильтры | M |

### Овердрайвы, дисторшны, фузы (утверждено 2026-12-10)

Овердрайвы:

| Устройство | Схема / характер | Слож. |
|---|---|---|
| Ibanez TS808 / TS9 | ОУ, кремниевые диоды в ООС, средний «горб», Drive / Tone / Level; переключатель 808/TS9 | S |
| Klon Centaur | чистая подмешка + клиппинг германием, питание 18 В; Gain / Treble / Output | M |
| Boss BD-2 Blues Driver | дискретные каскады, прозрачный «ламповый» перегруз; Level / Tone / Gain | S |
| Boss SD-1 Super OverDrive | асимметричный клиппинг (3 диода), ярче TS; Level / Tone / Drive | S |
| Fulltone OCD | МОП-транзисторный клиппинг, режимы HP / LP; Volume / Drive / Tone | S |
| Paul Cochrane Timmy | прозрачный, Bass / Treble срезы, 3 вида клиппинга | S |
| Marshall Bluesbreaker | «прозрачный» Marshall-драйв (основа Morning Glory, King of Tone); Gain / Tone / Volume | S |
| Analogman King of Tone | два канала Bluesbreaker-типа, OD / Boost / Distortion | M |
| Hermida Zendrive | Dumble-перегруз, Voice-ручка, плотная середина | S |
| Horizon Precision Drive | «прищепка» перед хай-гейн усилителем: Attack, гейт, срез низа | S |

Дисторшны:

| Устройство | Схема / характер | Слож. |
|---|---|---|
| ProCo RAT | ОУ LM308 с медленным slew rate, диоды на землю, фильтр-регулятор; Distortion / Filter / Volume | S |
| Boss DS-1 | транзисторный буст + ОУ, жёсткий клиппинг, Big Muff-подобный тон; Tone / Level / Dist | S |
| MXR Distortion+ | германиевые диоды на землю, простая схема; Output / Distortion | S |
| Boss DS-2 Turbo | DS-1 + режим Turbo (подъём середины) | S |
| Boss MT-2 Metal Zone | двухкаскадный клиппинг + полупараметрический эквалайзер | M |
| Boss HM-2 Heavy Metal | «шведская бензопила»: сильные пики на 100 Гц и 1 кГц | S |
| Suhr Riot | RAT-подобный, режимы клиппинга, Voice | S |
| Friedman BE-OD | плотный хай-гейн «усилитель в педали», Bass / Treble / Presence, Tight | M |

Фузы:

| Устройство | Схема / характер | Слож. |
|---|---|---|
| Dallas Fuzz Face (германий / кремний) | 2 транзистора, реагирует на громкость гитары (чистится ручкой) | M |
| EHX Big Muff Pi (Ram's Head / NYC) | 4 каскада, 2 пары диодов, тон-стек с «вырезом» середины | S |
| Maestro FZ-1 Fuzz-Tone | 60-е, рваный «трескучий» фуз | M |
| Sola Sound Tone Bender MkII | 3 германиевых транзистора, жирный и агрессивный | M |
| Univox Super-Fuzz | октавный фуз (выпрямление), режим с вырезом середины | M |
| Z.Vex Fuzz Factory | нестабильный: гейт, сплаттер, самовозбуждение (Stab / Comp / Drive / Gate) | L |

Движок: своя реализация по схемам (без GPL-кода). Входной и выходной фильтры каждой схемы, нелинейность
клиппинга (диоды / транзисторы / ОУ с ограничением), передискретизация 4x против алиасинга,
для фузов — зависимость от уровня входа и «очистка» громкостью гитары.

## 3. Общие движки DSP

| Движок | Где используется |
|---|---|
| Dispersive Spring (allpass-каскады + chirp) | Holy Grail, HOF2, RV-6, M300, Polara, RE-20, Topanga (с ламповым драйвом) |
| Dattorro Plate | HOF2, RV-6, M300, Polara |
| FDN Room / Hall / Church (есть `FdnReverb.h`) | почти все ревербы |
| Shimmer (питч в петле) | HOF2, RV-6, Eterna, Polara Halo |
| Reverse / Swell | DD-20, TimeFactor, Polara, Mobius AutoSwell |
| Short-delay cloud («drag») | Afterneath, Horoscope Diffuse |
| Tape (wow/flutter, сатурация, головки) | RE-20, TimeFactor Tape, DD-20 Tape, Gen Loss |
| BBD (clock, компандер, anti-alias) | DM-2W, Rubberneck, CE-2W, BF-3, VB-2W, ACV-1, Big Time Analog |
| Digital delay + характер АЦП | DD-3, DD-20, TimeFactor |
| Echo sequencer | Horoscope |
| Phaser OTA / JFET | PH-3, Mobius, Mod 11, Mako, MD-* |
| Uni-Vibe (схемная) | Mobius Vibe, MD-500 |
| Tremolo (опто / bias / pattern / harmonic) | TR-2, Crossflow, Mobius, Mako |
| Rotary | RT-2, Mobius |
| Polyphonic pitch (фазовый вокодер / PSOLA) | PS-6, OC-5, XS-1/100, Rainbow Machine, MO-2 |
| Filter / Formant / Ring | Mobius, Mod 11, Echoflanger |
| Spectral codec (MDCT) | Lossy |
| Micro-looper / буфер | Sweet Pine, TimeFactor Looper, Big Time |

Точность: без доступа к железу модели строятся по схемам, мануалам и опубликованным описаниям.
Если появятся замеры (импульсы, свип, записи), подгоним параметры по ним.

## 4. Порядок работы

0. **Каркас**: FaceSpec + векторный рендер + плитка-силуэт + регистр движков; переделка инспектора.
1. **Иконы (S)**: DD-3, DM-2W, TR-2, CE-2W, BF-3, PH-3, VB-2W, Holy Grail, Topanga, RE-20.
2. **Мультирежимные (M)**: RV-6, HOF2, M300, Polara, DD-20, Rubberneck, Mod 11, Mako, Astra, ACV-1,
   Crossflow, Gen Loss MKII, Afterneath, Eterna, Splash, Echoflanger, DC-2W, CE-5, CH-1, PS-6, OC-5.
3. **Флагманы и эксперименты (L)**: TimeFactor, Mobius, MD-200/500, Big Time, Horoscope, Sweet Pine,
   Lossy, Rainbow Machine, XS-1/100, MO-2, Zoia-патчи.

## 5. Реализация (решения от 2026-12-09)

Пользователь: делать **все** педали из списка (кроме не найденной Normal Devices «Whether»), дизайн чуть
реалистичнее (мягкие градиенты, металл, хром, мягкие тени, лёгкие сколы краски; без гранжевых дыр и
штриховки), и свой DSP для каждой педали. Порядок: каркас -> реверберация -> дилеи -> модуляция.

Архитектура:
- `Source/UI/PedalFace.{h,cpp}`: FaceSpec с явными координатами (FKnob, FSwitch, FButtons, FFader,
  FStomp, FLed, FText, FScreen, FPanel, plates). Хелперы bossCompact / bossTwin / box. Подписи под ручкой
  не пересекают края панелей и зазор между педалями Twin.
- `Source/Pedals/PedalBlock.{h,cpp}`: PedalDef {typeId, name, category, colour, info, params, make engine,
  face}; PedalBlock : Block вызывает PedalEngine::process (L, R, n, paramValues, PedalContext{bpm,...}).
  Реестр getPedals(); Chain::createRawBlock и getEffectModels() добавляют педали (модель = педаль).
- `Source/Dsp/PedalDsp.h`: LFO, SVF, Spring (dispersive allpass), Dattorro plate, FDN (FdnReverb.h),
  shimmer, reverse, BBD, tape, phaser, uni-vibe, pitch shift, STFT (Lossy).
- Файлы педалей: `Source/Pedals/ReverbPedals.cpp`, `DelayPedals.cpp`, `ModPedals.cpp`, `BossModPedals.cpp`.
- 5 предварительных моделей (Compact Digital Delay и т.д. на стоковых движках) заменяются настоящими.

Сверка органов управления (по мануалам и описаниям; «≈» = приблизительно):
- Holy Grail Nano: Reverb + Spring/Hall/Flerb.
- HOF2: Decay, Tone, Level, Mode (Spring, Hall, Room, Church, Plate, Lo-Fi, Mod, Tile, Shimmer, TonePrint),
  тумблер pre-delay; MASH-футсвич.
- RV-6: E.Level, Tone, Time, Mode (Hall, Plate, Room, Spring, Modulate, +Delay, Shimmer, Dynamic).
- Eterna Gold ≈: Mix, Shimmer, Decay + Swell (60 с хвосты, 4 октавы, shimmer-swell).
- Topanga: Dwell, Tone, Mix, Volume (6G15, ламповый преамп).
- Polara: Level, Liveliness, Decay, Type (Room, Plate, Reverse, Modulated, Halo, Hall, Spring), Tails.
- Afterneath: Length, Diffuse, Dampen, Drag, Reflect, Mix.
- M300: Decay, Tone (push = режим), Mix; Plate, Spring, Epic, Mod, Room, Pad (октава от Tone); LED-колонка.
- Splash Mk3: Excite, Mix (макс = kill dry), Decay, Volume, 3-поз. алгоритм.
- Lossy: Filter, Freq, Speed, Global, Loss, Verb; Slope 6/24/96; Freeze; Gate.
- Sweet Pine ≈: Dream, Echo (5–500 мс), Memory, Mix; октава вверх/вниз; Infinite.
- Horoscope: Blend, Feedback, Time Div/Tone, Constellation, Sequence, Step Rate, Drift; Precise/Diffuse; Auto/Manual.
- TimeFactor: Delay Mix, Delay A/B, Feedback A/B, Depth, Speed, Filter, Xnob + тип (Digital, Vintage, Tape,
  Mod, Ducked, Band, Filter Pong, MultiTap, Reverse, Looper); 3 футсвича, дисплей.
- RE-20: 8 ручек: Mode Selector, Bass, Treble, Reverb Vol (верх); Input, Repeat Rate, Intensity, Echo Vol (низ).
- DD-3: E.Level, F.Back, D.Time, Mode (S 12.5–50, M 50–200, L 200–800 мс, Hold).
- DD-20: E.Level, F.Back, Tone, Mode (11), Time (push), дисплей, Memory/Tap.
- DM-2W: Repeat Rate, Echo, Intensity, Std (20–300 мс) / Custom (40–800 мс); пурпурный.
- Rubberneck: Gain, Tone, Time (30–1000 мс), Repeats, Rate/Depth, Regen; Tap ratio, Tails; Rubberneck-футсвич.
- Big Time: фейдеры Color, Time, Cluster, Tilt EQ, Feedback, Wet; 5 кнопок (Voicing HiFi/Focus/Warm/Analog,
  Motion Off/Sine/Square/Env, Scale Off/Chromatic/Oct+4+5/Octave, State, Shift); 2 футсвича.
- Mobius: Speed, Depth, Level, Param 1, Param 2; Type/Value энкодеры; A/B/Tap; 12 машин.
- Mod 11: Type (Tremolo, Harmony, Vibrato, Uni, Chorus, Rotary, Flange, TZF, Phaser, Pitch Shift, Filter),
  Depth, Rate, Volume/Colour, Mode.
- Astra ≈: Chorus Brigade (Chorus/Vibrato), Flanger/Dblr, Trem 65 (Sine/Square), A/B; кремовый корпус.
- Mako M1 ≈: Chorus, Phaser, Tremolo, Vibrato, Rotary, Filter; Rate, Depth, Tweak, Tune, Lo-Fi, Tone; синий.
- Rainbow Machine: Pitch (кварта вниз .. терция вверх), Primary, Secondary, Tracking, Tone, Magic.
- ACV-1: Time (3.1–59 мс), Rate, Amount, Feedback, Tone (tilt), Mix; Phase, Wave (tri/sine/square), Exp.
- Crossflow: Rate, Depth, Shape (9 волн + random), Volume/Spread, LFO Rate/Shape; +10 dB буст.
- Echoflanger: Feedback, Rate, Width, Tune, Volume; режимы Filter Matrix, Flange, Chorus, Slap Back,
  Chorus+Flange, Slap Back+Filter Matrix; Blend; белый корпус.
- Generation Loss MKII: Wow, Volume, Model (12 EQ), Flutter, Saturate/Gen, Failure/HP; hiss, dropouts.
- Zoia: сетка 5×8, OLED, энкодер, 3 футсвича -> фиксированные патчи.
- Boss: BF-3 (Manual, Res, Depth, Rate; Std/Ultra/Gate-Pan/Momentary), CE-2W (Rate, Depth; CE-2/CE-1/VIB),
  CE-5 (E.Level, Rate, Depth, Filter Lo/Hi), CH-1 (E.Level, EQ, Rate, Depth), DC-2W (кнопки 1–4, Std/S-Custom),
  MD-200 (Rate, Depth, Level, A/B/C, 12 режимов), MD-500, MO-2 (Balance, Lo, Hi, Mode 1–3),
  OC-5 (Direct, -1 Oct, -2 Oct, +1 Oct/Range; Vintage/Poly), PH-3 (Rate, Depth, Res, Mode 4/8/10/12/Rise/Fall/Step),
  PS-6 (Balance, Key, Shift, Mode Harmony/Pitch/Detune/S-Bend), RT-2 ≈, TR-2 (Rate, Wave, Depth),
  VB-2W (Rate, Depth, Rise Time; Std/Custom), XS-1 (Balance, Shift; Pedal Mode, Shift Direction), XS-100 ≈.

### Статус (2026-12-09)
- Готово: каркас (PedalBlock, реестр, trails), DSP-ядро `Source/Dsp/PedalDsp.h` (ReverbCore: FDN / Dattorro plate /
  spring tank, shimmer, flerb, reverse, lo-fi, swell, duck, gate, echo; EchoLine, Reverser, ModDelay, Svf, Lfo).
- Реверберации (11): Grail Verb, Hall Of Glory, Compact Verb 6, Eternal Gold, Canyon Spring, Polar Verb, Night Cavern
  (свой cloud-движок), M-Verb 300, Splash Tank, Pine Dream. Packet Loss (Lossy) убран по просьбе пользователя: слишком грязный.
  Horoscope будет сделан вместе с дилеями; Whether ждёт уточнения.
- Самопроверка звука: `VIBEFX_PEDAL_TEST=<файл>` (NaN, пики, хвосты). Промежуточные скриншоты: docs/pedal-style/progress/.
- Далее: дилеи (8), затем модуляция.

### 2026-12-09 — дилеи готовы
- 8 дилеев: Time Element (TimeFactor), Twin Tape Echo (RE-20), Compact Delay 3 (DD-3), Giga Delay 20 (DD-20), Analog Echo 2W (DM-2W), Rubber Neck (Rubberneck), Grand Time (Big Time), Star Sign (Horoscope). Общее ядро `Source/Dsp/DelayCore.h`.
- Реверб Cosmonaut (Shift Line Astronaut): раскладка ручек приблизительная, мануал не прочитан.
- Синхронизации дилеев с темпом пока нет.
- Следующее: модуляция.

### 2026-12-10 — модуляция, партия 2
- 8 педалей в `Source/Pedals/ModPedals2.cpp`: Rotary 2 (RT-2), Modulation 200 (MD-200, 12 типов), Modulation 500
  (MD-500, 16 из 28 типов + Direct), Multi Overtone 2 (MO-2), Octave 5 (OC-5: Vintage = аналоговый делитель, только одна нота;
  Poly = шифтер с фильтром Range), Harmonist 6 (PS-6: Harmony по тональности Key через детектор высоты, Pitch, Detune, S-Bend),
  Poly Shifter 1 (XS-1: Fixed/Bend/Dive), Poly Shifter 100 (XS-100: два голоса + Direct).
- Новые блоки `Source/Dsp/PitchCore.h`: Shifter (WSOLA, как в блоке Pitch), OctaveDivider, Rotor.
- Шифтер временной (не фазовый вокодер): аккорды держит, но на больших интервалах слышна зернистость. Улучшение позже.
- MD-500: недостающие типы (Classic Vibe, Duet, разновидности ротора и т.п.) не сделаны; тап-темпа нет.

### 2026-12-10 — модуляция, партия 3 (бутик)
- 9 педалей в `Source/Pedals/ModPedals3.cpp`: Twelve Loop (Mobius, 12 машин), Modulus 11 (Mod 11), Astral Mod (Astra:
  Chorus/Vibrato, Flanger/Doubler, Trem sine/square), Reef M1 (Mako M1, 6 программ + Lo-Fi), Prism Engine (Rainbow Machine),
  Bucket Line 1 (ACV-1), Cross Current (Crossflow, 10 волн + LFO по скорости), Echo Flange (Echoflanger, 6 режимов),
  Copy Of A Copy (Generation Loss MKII, 6 моделей машин).
- Общие движки перенесены в `Source/Pedals/ModEngines.h`; MultiModEngine получил типы Formant, Pattern Trem, Destroyer,
  Quadrature (частотный сдвиг через Хилберт), Thru-Zero, Pitch Shift и общий Lo-Fi. MD-500 автоматически видит новые типы.
- Самотест теперь прогоняет все положения селектора режимов (уровень и NaN по каждому режиму).
- Zoia отложена по решению пользователя (2026-12-10). Не сделано: тап-темп у мультиэффектов, раскладка Astra/Mako/Echoflanger приблизительная.

### 2026-12-10 — драйвы, партия 1: овердрайвы
- 10 педалей в `Source/Pedals/DrivePedals.cpp`: Green Drive 808 (TS808/TS9), Golden Steed (Klon), Blues Drive 2 (BD-2),
  Super Drive 1 (SD-1), Compulsive Drive (OCD), Timid Drive (Timmy), Breaker Blues (Bluesbreaker), Royal Tone (King of Tone),
  Zen Garden (Zendrive), Exact Drive (Precision Drive, со встроенным гейтом).
- Ядро `Source/Dsp/DriveCore.h`: до двух каскадов клиппинга, передискретизация 8x (JUCE Oversampling, полифазный IIR),
  кривые диодов кремний / германий / LED / MOSFET / ОУ / транзистор, «чистое + клип» для схем с диодами в ООС, подмешивание
  чистого (Klon), пост-эквалайзер, гейт.
- Самотест для драйвов: уровень на гитарном сигнале при гейне 0 / по умолчанию / максимум и алиасинг на 2.5 кГц
  (сейчас −48…−94 dB на максимуме). Громкость по умолчанию выровнена к +1 dB.
- Партии 2 (дисторшны) и 3 (фузы) отложены по решению пользователя (2026-12-10).
