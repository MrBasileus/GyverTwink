// Хост-тесты прошивки: настоящие parsing.ino, switcher.ino, power.ino и effects.ino
// собираются на ПК вместе с заглушками из host_stubs.h (см. tests/README.md).
#include "host_env.h"
#include "minitest.h"

// ---- помощники ----
typedef std::vector<uint8_t> Bytes;

static void resetAll() {
  cfg = Cfg();
  mm = MM();
  pwr = Pwr();
  for (auto& e : effs) e = Effects();
  fxDefaults(effsX);
  fire2Defaults(fire2);
  windowFx = WindowSettings();
  evening = EveningSettings();
  EEevening = EEManager(evening);
  lighting = LightSettings();
  customFx = CustomSettings();
  EEcustom = EEManager(customFx);
  for (auto& s : styles) s = FxStyle();
  EEstyles = EEManager(styles);
  EEwindow = EEManager(windowFx);
  colorOrder = ColorOrder();
  sched = Sched();   // расписание и часы
  fakeEpoch() = 0;
  fakeNtpOn() = false;
  schedNtp = false;
  schedLastMin = 0;
  guard = Guard();   // защита токеном выключена, таблица неверных попыток пуста
  memset(guardCnt, 0, sizeof(guardCnt));
  memset(guardLocked, 0, sizeof(guardLocked));
  memset(guardIp, 0, sizeof(guardIp));
  fakeClientIp() = 0x0A00000A;
  memset(xy, 0, sizeof(xy));
  for (auto& l : leds) l = CRGB();
  stripObj = CLEDController();
  stripObj.record = false;
  stripObj.setLeds(leds, LED_MAX);
  udp.in.clear();
  udp.out.clear();
  forceTmr = Timer(30000, false);
  hlTmr = Timer(60000, false);
  otaTmr = Timer(300000, false);
  otaBusy = false;
  otaRebootAt = 0;
  Update = UpdateClass();
  ESP = EspClass();
  btn = EncButtonStub();
  vcRun = false;
  vcFrame = -1;
  vcDelay = VC_DELAY_DEFAULT;
  vcStep = VC_STEP_DEFAULT;
  switchTmr = Timer(0, false);
  offTmr = Timer(60000, false);
  calibF = false;
  curEff = forceEff = 0;
  EEcfg = EEManager(cfg);
  EEeff = EEManager(effs);
  EEfx = EEManager(effsX);
  EEsched = EEManager(sched);
  EEguard = EEManager(guard);
  EExy = EEManager(xy);
  EEmm = EEManager(mm);
  EEpwr = EEManager(pwr);
  LittleFS.files.clear();
  LittleFS.failWrites = false;
  memset(scenes, 0, sizeof(scenes));
  memset(sceneMapN, 0, sizeof(sceneMapN));
  fakeMillis() += 1000;   // чтобы не попасть в "антидребезг" предыдущего теста
}

static void push(const Bytes& b) { udp.in.push_back(b); }

// пакет старого клиента: 'G','T', cmd, args...
static Bytes oldPkt(std::initializer_list<int> a) {
  Bytes b = {'G', 'T'};
  for (int v : a) b.push_back((uint8_t)v);
  return b;
}
// пакет с запросом ACK: 'G','T', cmd|0x80, seq, args...
static Bytes ackPkt(int seq, std::initializer_list<int> a) {
  Bytes b = {'G', 'T'};
  bool first = true;
  for (int v : a) {
    b.push_back((uint8_t)(first ? (v | 0x80) : v));
    if (first) b.push_back((uint8_t)seq);
    first = false;
  }
  return b;
}
// отправить пакет старого клиента и обработать (время сдвигается, чтобы пройти "антидребезг")
static void send(std::initializer_list<int> a) {
  fakeMillis() += 60;
  push(oldPkt(a));
  parsing();
}
static void sendAck(int seq, std::initializer_list<int> a) {
  push(ackPkt(seq, a));
  parsing();
}
static int seqCounter = 0;
// seq не должен повторяться между тестами: прошивка помнит последний seq в статической переменной
static int newSeq() { return (seqCounter += 7) & 0xFF; }
static Bytes lastOut() { return udp.out.empty() ? Bytes() : udp.out.back(); }

// ================= старые клиенты =================
TEST(old_client_sets_brightness) {
  resetAll();
  send({2, 2, 77});
  CHECK_EQ(cfg.bright, 77);
  CHECK(EEcfg.updates > 0);
  CHECK(udp.out.empty());   // старые клиенты ответа на запись не получают
}

TEST(old_client_debounce_drops_fast_repeat) {
  resetAll();
  send({2, 2, 10});
  push(oldPkt({2, 2, 20}));   // сразу, без паузы
  parsing();
  CHECK_EQ(cfg.bright, 10);
  send({2, 2, 30});
  CHECK_EQ(cfg.bright, 30);
}

TEST(garbage_is_ignored) {
  resetAll();
  send({'X', 'Y', 2, 2, 5});   // неверный заголовок
  push(Bytes{'G', 'T'});
  parsing();
  push(Bytes{'G'});
  parsing();
  CHECK_EQ(cfg.bright, 100);
  CHECK(udp.out.empty());
}

TEST(oversize_packet_does_not_overflow) {
  resetAll();
  Bytes big = {'G', 'T', 2, 2, 55};
  big.resize(200, 0xEE);   // сборка с AddressSanitizer поймает выход за ubuf
  fakeMillis() += 60;
  push(big);
  parsing();
  CHECK_EQ(cfg.bright, 55);
  Bytes exact = {'G', 'T', 2, 2, 56};
  exact.resize(MAX_UDP_PACKET, 0);   // ровно по границе буфера
  fakeMillis() += 60;
  push(exact);
  parsing();
  CHECK_EQ(cfg.bright, 56);
}

TEST(query_ip) {
  resetAll();
  uint32_t t = fakeMillis() + 60;
  send({0});
  CHECK_EQ(udp.out.size(), 1);
  Bytes r = lastOut();
  CHECK_EQ(r.size(), 4);
  CHECK(r[2] == 0 && r[3] == 42);
  CHECK(fakeMillis() >= t + 84);   // задержка myIP[3]*2 против одновременных ответов
}

TEST(query_cfg_reply) {
  resetAll();
  cfg.ledAm = 345;
  cfg.power = 1;
  cfg.bright = 200;
  cfg.autoCh = 1;
  cfg.rndCh = 0;
  cfg.prdCh = 7;
  cfg.turnOff = 1;
  cfg.offTmr = 90;
  send({1});
  Bytes r = lastOut();
  CHECK_EQ(r.size(), 12);
  const uint8_t want[10] = {1, 3, 45, 1, 200, 1, 0, 7, 1, 90};
  for (int i = 0; i < 10; i++) CHECK_EQ(r[2 + i], want[i]);
}

// ================= проверка входных данных =================
TEST(led_amount_is_clamped) {
  resetAll();
  send({2, 0, 255, 255});
  CHECK_EQ(cfg.ledAm, LED_MAX);
  CHECK_EQ(stripObj.count, LED_MAX);
  send({2, 0, 0, 0});
  CHECK_EQ(cfg.ledAm, 1);
  send({2, 0, 1, 20});
  CHECK_EQ(cfg.ledAm, 120);
  CHECK_EQ(stripObj.count, 120);
}

TEST(calibration_index_is_checked) {
  resetAll();
  send({3, 0});
  CHECK(calibF);
  send({3, 1, 10, 1, 9, 9});   // номер 1001 > LED_MAX: игнорируется
  CHECK_EQ(xy[0][0], 0);
  CHECK_EQ(xy[LED_MAX - 1][0], 0);
  send({3, 1, 10, 0, 11, 22});   // номер 1000: только сохранить координаты последнего (xy[999])
  CHECK_EQ(xy[LED_MAX - 1][0], 11);
  CHECK_EQ(xy[LED_MAX - 1][1], 22);
  send({3, 1, 0, 3, 33, 44});   // номер 3: сохраняем координаты 2-го, зажигаем 3-й
  CHECK_EQ(xy[2][0], 33);
  CHECK_EQ(xy[2][1], 44);
  CHECK(leds[3] == CRGB(CRGB::White));
  CHECK_EQ(stripObj.shown.back(), 200);
}

TEST(calibration_finish_computes_bounds) {
  resetAll();
  cfg.ledAm = 4;
  const uint8_t pts[4][2] = {{10, 40}, {50, 20}, {30, 90}, {20, 60}};
  memcpy(xy, pts, sizeof(pts));
  send({3, 0});
  send({3, 2});
  CHECK(!calibF);
  CHECK_EQ(mm.minX, 10);
  CHECK_EQ(mm.maxX, 50);
  CHECK_EQ(mm.minY, 20);
  CHECK_EQ(mm.maxY, 90);
  CHECK_EQ(mm.w, 40);
  CHECK_EQ(mm.h, 70);
  CHECK(EExy.nows > 0 && EEmm.nows > 0);
}

TEST(effect_select_and_edit) {
  resetAll();
  effs[5].fav = false;
  effs[5].scale = 11;
  effs[5].speed = 22;
  send({4, 0, 5});
  Bytes r = lastOut();
  CHECK_EQ(r.size(), 6);
  CHECK(r[2] == 4 && r[3] == 0 && r[4] == 11 && r[5] == 22);
  CHECK_EQ(forceEff, 5);
  CHECK(forceTmr.state());
  send({4, 2, 99});
  send({4, 3, 77});
  send({4, 1, 1});
  CHECK(effs[5].fav);
  CHECK_EQ(effs[5].scale, 99);
  CHECK_EQ(effs[5].speed, 77);
}

TEST(effect_index_is_checked) {
  resetAll();
  forceEff = 3;
  udp.out.clear();
  send({4, 0, EFFECT_COUNT});   // нет такого эффекта
  send({4, 0, 255});
  CHECK_EQ(forceEff, 3);
  CHECK(udp.out.empty());
  send({4, 0, EFFECT_COUNT - 1});   // последний новый эффект есть
  CHECK_EQ(forceEff, EFFECT_COUNT - 1);
}

TEST(new_effect_settings_go_to_their_own_block) {
  resetAll();
  Effects before[ACTIVE_PALETTES * 2];
  memcpy(before, effs, sizeof(effs));
  send({4, 0, ACTIVE_PALETTES * 2 + 2});   // огонь
  CHECK_EQ(forceEff, ACTIVE_PALETTES * 2 + 2);
  Bytes r = lastOut();   // ответ с настройками нового эффекта
  CHECK_EQ(r.size(), 6);
  CHECK(r[2] == 4 && r[3] == 1 && r[4] == effsX[2].scale && r[5] == effsX[2].speed);
  send({4, 1, 0});
  send({4, 2, 99});
  send({4, 3, 77});
  CHECK(!effsX[2].fav);
  CHECK_EQ(effsX[2].scale, 99);
  CHECK_EQ(effsX[2].speed, 77);
  CHECK(EEfx.updates > 0);
  CHECK(memcmp(before, effs, sizeof(effs)) == 0);   // блок старых эффектов не тронут
}

// ================= расширения протокола =================
TEST(capabilities_and_power_limit) {
  resetAll();
  send({5});
  CHECK(lastOut() == (Bytes{'G', 'T', 5, 1}));
  send({7});
  CHECK(lastOut() == (Bytes{'G', 'T', 7, 0, 0}));
  send({2, 9, 3, 50});
  CHECK_EQ(pwr.maxMa, 350);
  CHECK(EEpwr.updates > 0);
  send({7});
  CHECK(lastOut() == (Bytes{'G', 'T', 7, 3, 50}));
}

TEST(unknown_command_is_silent_for_old_clients) {
  resetAll();
  send({99});
  CHECK(udp.out.empty());
}

// ================= ACK =================
TEST(ack_executes_and_confirms) {
  resetAll();
  int s = newSeq();
  sendAck(s, {2, 2, 50});
  CHECK_EQ(cfg.bright, 50);
  CHECK_EQ(udp.out.size(), 1);
  CHECK(lastOut() == (Bytes{'G', 'T', 6, 2, (uint8_t)s, 0}));
}

TEST(ack_shifts_arguments_correctly) {
  resetAll();
  sendAck(newSeq(), {2, 0, 1, 20});
  CHECK_EQ(cfg.ledAm, 120);
  cfg.turnOff = true;
  sendAck(newSeq(), {2, 7});   // без значения: прошивка видит 0
  CHECK(!cfg.turnOff);
}

TEST(ack_duplicate_is_not_executed_twice) {
  resetAll();
  int s = newSeq();
  sendAck(s, {2, 6});   // следующий эффект
  CHECK_EQ(curEff, 1);
  sendAck(s, {2, 6});   // повтор с тем же seq (ACK потерялся)
  CHECK_EQ(curEff, 1);
  CHECK_EQ(udp.out.size(), 2);
  CHECK(udp.out[0] == udp.out[1]);   // ACK повторён
  int s2 = newSeq();
  sendAck(s2, {2, 6});   // новая команда выполняется
  CHECK_EQ(curEff, 2);
}

TEST(ack_duplicate_keeps_newer_state) {
  resetAll();
  int s = newSeq();
  sendAck(s, {2, 2, 10});
  cfg.bright = 99;   // состояние изменилось после выполнения
  sendAck(s, {2, 2, 10});   // запоздавший повтор не должен его затирать
  CHECK_EQ(cfg.bright, 99);
}

TEST(ack_queries_are_reexecuted) {
  resetAll();
  int s = newSeq();
  sendAck(s, {1});
  CHECK_EQ(udp.out.size(), 2);   // данные + ACK
  sendAck(s, {1});
  CHECK_EQ(udp.out.size(), 4);   // повтор запроса снова даёт данные
  s = newSeq();
  sendAck(s, {7});
  sendAck(s, {7});
  CHECK_EQ(udp.out.size(), 8);
  s = newSeq();
  sendAck(s, {4, 0, 2});
  sendAck(s, {4, 0, 2});
  CHECK_EQ(udp.out.size(), 12);
}

TEST(ack_skips_debounce) {
  resetAll();
  push(ackPkt(newSeq(), {2, 2, 10}));
  push(ackPkt(newSeq(), {2, 2, 20}));   // без паузы между пакетами
  parsing();
  parsing();
  CHECK_EQ(cfg.bright, 20);
}

TEST(ack_reports_invalid_arguments_and_unknown_commands) {
  resetAll();
  int s = newSeq();
  sendAck(s, {3, 1, 10, 1, 0, 0});   // номер светодиода 1001
  CHECK(lastOut() == (Bytes{'G', 'T', 6, 3, (uint8_t)s, 1}));
  sendAck(s, {3, 1, 10, 1, 0, 0});   // повтор: тот же статус
  CHECK(lastOut() == (Bytes{'G', 'T', 6, 3, (uint8_t)s, 1}));
  s = newSeq();
  sendAck(s, {4, 0, 200});
  CHECK(lastOut() == (Bytes{'G', 'T', 6, 4, (uint8_t)s, 1}));
  s = newSeq();
  sendAck(s, {99});
  CHECK(lastOut() == (Bytes{'G', 'T', 6, 99, (uint8_t)s, 2}));
}

TEST(ack_short_packet_is_ignored) {
  resetAll();
  push(Bytes{'G', 'T', 0x82});
  parsing();
  CHECK(udp.out.empty());
}

// ================= смена эффектов =================
TEST(switch_without_favorites_does_not_hang) {
  resetAll();
  for (auto& e : effs) e.fav = false;
  for (auto& e : effsX) e.fav = false;
  fire2.e.fav = false;
  curEff = 4;
  switchEff();
  CHECK_EQ(curEff, 4);
  cfg.rndCh = 1;
  switchEff();
  CHECK_EQ(curEff, 4);
}

TEST(switch_sequential_skips_non_favorites_and_wraps) {
  resetAll();
  for (auto& e : effs) e.fav = false;
  for (auto& e : effsX) e.fav = false;
  fire2.e.fav = false;
  effs[3].fav = effs[7].fav = true;
  curEff = 0;
  switchEff();
  CHECK_EQ(curEff, 3);
  switchEff();
  CHECK_EQ(curEff, 7);
  switchEff();
  CHECK_EQ(curEff, 3);
}

TEST(switch_random_picks_only_favorites) {
  resetAll();
  for (auto& e : effs) e.fav = false;
  for (auto& e : effsX) e.fav = false;
  fire2.e.fav = false;
  effs[4].fav = effs[15].fav = true;
  cfg.rndCh = 1;
  bool saw4 = false, saw15 = false;
  for (int i = 0; i < 300; i++) {
    switchEff();
    CHECK(curEff == 4 || curEff == 15);
    saw4 |= curEff == 4;
    saw15 |= curEff == 15;
  }
  CHECK(saw4 && saw15);
}

TEST(switch_includes_new_effects_only_when_favorite) {
  resetAll();
  for (auto& e : effs) e.fav = false;
  for (auto& e : effsX) e.fav = false;   // (по умолчанию новые эффекты избранные, здесь проверяем флажок)
  fire2.e.fav = false;
  effs[3].fav = true;
  for (int i = 0; i < 40; i++) {
    switchEff();
    CHECK_EQ(curEff, 3);   // новые эффекты в обход не попадают
  }
  effsX[1].fav = true;   // бегущие огни
  curEff = 3;
  switchEff();
  CHECK_EQ(curEff, ACTIVE_PALETTES * 2 + 1);
  switchEff();
  CHECK_EQ(curEff, 3);   // после последнего - круг сначала
  for (auto& e : effs) e.fav = false;
  cfg.rndCh = 1;
  for (int i = 0; i < 30; i++) {
    switchEff();
    CHECK_EQ(curEff, ACTIVE_PALETTES * 2 + 1);   // случайный порядок тоже находит избранный новый
  }
}

// ================= порядок цветов ленты =================
TEST(color_order_permutes_bytes_for_the_strip_and_restores_the_frame) {
  resetAll();
  stripObj.setLeds(leds, LED_MAX);
  // по умолчанию GRB (как было до настройки): лента получает G, R, B
  CHECK_EQ(colorOrder.order, ORDER_GRB);
  leds[0] = CRGB(10, 20, 30);
  ledsShow(100);
  CHECK(stripObj.sent[0] == CRGB(20, 10, 30));
  CHECK(leds[0] == CRGB(10, 20, 30));   // кадр в ОЗУ вернулся: эффекты продолжают работать с обычными R, G, B
  CHECK_EQ(stripObj.shown.back(), 100);
  // все шесть порядков: уходит ровно то, что обещает таблица, и всегда возвращается исходное
  for (int o = 0; o < ORDER_COUNT; o++) {
    colorOrder.order = o;
    for (int i = 0; i < LED_MAX; i++) leds[i] = CRGB(i * 3 + 1, i * 5 + 2, i * 7 + 3);
    std::vector<CRGB> before(leds, leds + LED_MAX);
    ledsShow(255);
    byte v[3] = {before[0].r, before[0].g, before[0].b};
    CHECK(stripObj.sent[0] == CRGB(v[ORDER_PERM[o][0]], v[ORDER_PERM[o][1]], v[ORDER_PERM[o][2]]));
    bool same = true;
    for (int i = 0; i < LED_MAX; i++) same = same && leds[i] == before[i];
    CHECK(same);
  }
  // BRG (лента владельца): красный остаётся красным, зелёное и синее меняются местами
  colorOrder.order = 4;
  leds[0] = CRGB(255, 0, 0);
  leds[1] = CRGB(0, 255, 0);
  leds[2] = CRGB(0, 0, 255);
  ledsShow(255);
  CHECK(stripObj.sent[0] == CRGB(0, 255, 0));   // R уходит вторым байтом
  CHECK(stripObj.sent[1] == CRGB(0, 0, 255));   // G - третьим
  CHECK(stripObj.sent[2] == CRGB(255, 0, 0));   // B - первым
  // RGB - ничего не переставляется
  colorOrder.order = 0;
  leds[0] = CRGB(1, 2, 3);
  ledsShow(255);
  CHECK(stripObj.sent[0] == CRGB(1, 2, 3));
  // мусор в EEPROM - порядок по умолчанию
  colorOrder.order = 200;
  leds[0] = CRGB(10, 20, 30);
  ledsShow(255);
  CHECK(stripObj.sent[0] == CRGB(20, 10, 30));
}

TEST(color_order_correction_follows_the_channels) {
  resetAll();
  // поправка TypicalLEDStrip (R 255, G 176, B 240) должна идти за своим каналом, а не за позицией байта
  colorOrderApply();
  CHECK(stripObj.correction == CRGB(176, 255, 240));   // GRB: первый байт - G
  setColorOrder(4);                                    // BRG
  CHECK_EQ(colorOrder.order, 4);
  CHECK(stripObj.correction == CRGB(240, 255, 176));
  CHECK(EEcolor.updates > 0);                          // порядок записывается в EEPROM
  setColorOrder(0);
  CHECK(stripObj.correction == CRGB(255, 176, 240));
}

// ================= ограничение тока =================
TEST(power_limit_off_keeps_brightness) {
  resetAll();
  for (int i = 0; i < 100; i++) leds[i] = CRGB(CRGB::White);
  cfg.ledAm = 100;
  CHECK_EQ(limitedBright(255), 255);
  CHECK_EQ(limitedBright(77), 77);
}

TEST(power_limit_reduces_brightness_with_factor) {
  resetAll();
  for (int i = 0; i < 100; i++) leds[i] = CRGB(CRGB::White);
  cfg.ledAm = 100;
  pwr.maxMa = 1000;   // x0.7 = 700 мА, 5 В = 3500 мВт
  uint8_t b = limitedBright(255);
  CHECK_EQ(b, 41);   // без коэффициента 0.7 было бы 59
  uint32_t mW = calculate_unscaled_power_mW(leds, 100) * b / 256;
  CHECK(mW <= 3500);
}

TEST(power_limit_does_not_touch_dark_frame) {
  resetAll();
  cfg.ledAm = 100;
  pwr.maxMa = 1000;   // лимит 3500 мВт, чёрный кадр потребляет 100 * 5 = 500 мВт
  CHECK_EQ(limitedBright(200), 200);
}

// ================= эффекты =================
static void runEffect(int eff) {
  curEff = eff;
  forceTmr.stop();
  fakeMillis() += 40;
  effects();
}

TEST(thousand_leds_work_in_udp_web_and_every_effect) {
  resetAll();
  send({2, 0, 10, 0});   // 1000 светодиодов по UDP
  CHECK_EQ(cfg.ledAm, LED_MAX);
  CHECK_EQ(stripObj.count, LED_MAX);
  for (int i = 0; i < LED_MAX; i++) {
    xy[i][0] = (i * 7) & 255;
    xy[i][1] = (i * 13) & 255;
  }
  recalcBounds();
  for (int e = 0; e < EFFECT_COUNT; e++) {
    for (int f = 0; f < 3; f++) runEffect(e);
    CHECK(leds[LED_MAX - 1].r + leds[LED_MAX - 1].g + leds[LED_MAX - 1].b >= 0);   // главное - без выхода за массивы (ASan/UBSan)
  }
  send({3, 0});
  send({3, 1, 10, 0, 77, 88});   // калибровка доходит до последнего светодиода (после 500-го)
  CHECK(xy[LED_MAX - 1][0] == 77 && xy[LED_MAX - 1][1] == 88);
}

TEST(effects_survive_zero_height_and_full_strip) {
  resetAll();
  cfg.ledAm = LED_MAX;
  mm.h = 0;   // все светодиоды на одной линии: раньше деление на ноль
  mm.w = 0;
  for (int i = 0; i < LED_MAX; i++) {
    xy[i][0] = (uint8_t)(i * 3);
    xy[i][1] = 10;
  }
  runEffect(0);    // градиент
  runEffect(15);   // шум Перлина
  CHECK_EQ(stripObj.shown.size(), 2);
}

TEST(effects_respect_led_amount_and_limit) {
  resetAll();
  cfg.ledAm = 10;
  cfg.bright = 200;
  leds[10] = CRGB(1, 2, 3);   // за пределами ledAm
  for (int i = 0; i < 10; i++) {
    xy[i][0] = i * 20;
    xy[i][1] = i * 10;
  }
  runEffect(1);
  CHECK(leds[10] == CRGB(1, 2, 3));
  CHECK_EQ(stripObj.shown.back(), 200);   // лимит выключен
  pwr.maxMa = 30;                         // очень мало: яркость должна упасть
  runEffect(1);
  CHECK(stripObj.shown.back() < 200);
}

// ---- новые эффекты ----
static const int NEW0 = ACTIVE_PALETTES * 2;

// вертикальная гирлянда: светодиод 0 вверху (Y мал), последний внизу (Y велик, ось Y направлена вниз как в кадре камеры)
static void lineUp(int n) {
  cfg.ledAm = n;
  for (int i = 0; i < n; i++) {
    xy[i][0] = 100 + (i % 7);
    xy[i][1] = i * 200 / (n - 1);
  }
  recalcBounds();
}

static int sumRgb(int a, int b) {
  int s = 0;
  for (int i = a; i < b; i++) s += leds[i].r + leds[i].g + leds[i].b;
  return s;
}

TEST(new_effects_render_inside_the_strip_and_stay_alive) {
  resetAll();
  lineUp(100);
  leds[100] = CRGB(9, 8, 7);   // за пределами ledAm
  for (int e = 0; e < EXT_EFFECTS; e++) {
    for (auto& l : leds) l = CRGB();
    leds[100] = CRGB(9, 8, 7);
    size_t before = stripObj.shown.size();
    for (int f = 0; f < 120; f++) runEffect(NEW0 + e);   // 120 кадров: хватит и на искры, и на разгон дыхания
    CHECK_EQ(stripObj.shown.size(), before + 120);
    CHECK(leds[100] == CRGB(9, 8, 7));                    // ничего за пределами ledAm
    CHECK(sumRgb(0, 100) > 0);                            // эффект что-то показывает
  }
}

TEST(new_effects_survive_zero_size_map_and_extreme_settings) {
  resetAll();
  cfg.ledAm = LED_MAX;
  for (int i = 0; i < LED_MAX; i++) xy[i][0] = xy[i][1] = 77;   // все в одной точке: ширина и высота 0
  recalcBounds();
  CHECK(mm.w == 0 && mm.h == 0);
  const int settings[][2] = {{0, 0}, {255, 255}, {0, 255}, {255, 0}, {128, 128}};
  for (int e = 0; e < EXT_EFFECTS; e++) {
    for (auto& s : settings) {
      effsX[e].scale = s[0];
      effsX[e].speed = s[1];
      for (int f = 0; f < 5; f++) runEffect(NEW0 + e);
    }
  }
  CHECK(true);   // главное - без деления на ноль и выхода за массивы (ASan/UBSan)
}

TEST(fire_is_hotter_at_the_bottom_than_at_the_top) {
  resetAll();
  lineUp(300);
  for (int f = 0; f < 40; f++) runEffect(NEW0 + 2);
  int top = sumRgb(0, 60), bottom = sumRgb(240, 300);
  CHECK(bottom > top * 2);
}

// ---- «Огонь v2»: номер FIRE2_EFF, четыре параметра в fire2 ----
static int countLeds(int a, int b, CRGB c) {
  int n = 0;
  for (int i = a; i < b; i++) n += leds[i] == c;
  return n;
}

TEST(fire2_is_hotter_at_the_bottom_than_at_the_top) {
  resetAll();
  lineUp(300);
  fire2.sparks = 0;
  for (int f = 0; f < 40; f++) runEffect(FIRE2_EFF);
  CHECK(sumRgb(240, 300) > sumRgb(0, 60) * 2);
}

TEST(fire2_palette_interpolates_between_six_levels) {
  resetAll();
  CHECK(fire2.col[0][0] == 0 && fire2.col[0][1] == 0 && fire2.col[0][2] == 0);   // по умолчанию самый холодный уровень - чёрный
  CHECK(fire2Color(0) == CRGB(0, 0, 0));
  for (int l = 0; l < FIRE2_LEVELS; l++) {
    fire2.col[l][0] = 10 + l * 40;
    fire2.col[l][1] = 200 - l * 30;
    fire2.col[l][2] = l * 5;
  }
  for (int l = 0; l < FIRE2_LEVELS; l++) {   // уровни лежат на жаре 0, 51, 102, 153, 204, 255
    CHECK(fire2Color(l * 51) == CRGB(fire2.col[l][0], fire2.col[l][1], fire2.col[l][2]));
  }
  CHECK(fire2Color(255) == CRGB(fire2.col[5][0], fire2.col[5][1], fire2.col[5][2]));
  CRGB mid = fire2Color(25);   // между уровнями 0 и 1: цвет между ними
  CHECK(mid.r > fire2.col[0][0] && mid.r < fire2.col[1][0]);
  CHECK(mid.g < fire2.col[0][1] && mid.g > fire2.col[1][1]);   // убывающий канал тоже интерполируется без переполнения
  CHECK(fire2Color(-5) == fire2Color(0) && fire2Color(999) == fire2Color(255));   // вне шкалы - крайние уровни
}

TEST(fire2_uses_the_palette_for_the_whole_flame) {
  resetAll();
  lineUp(300);
  fire2.sparks = 0;
  fire2.flicker = 0;
  fire2.shape = 0;
  for (auto& c : fire2.col) c[0] = c[1] = c[2] = 0;
  fire2.col[5][2] = 255;   // горячий уровень - чисто синий, остальные чёрные
  for (int f = 0; f < 20; f++) runEffect(FIRE2_EFF);
  bool onlyBlue = true;
  for (int i = 0; i < 300; i++) onlyBlue = onlyBlue && leds[i].r == 0 && leds[i].g == 0;
  CHECK(onlyBlue);
  CHECK(sumRgb(240, 300) > 0);   // внизу жарче: синий есть
}

TEST(fire2_sparks_appear_only_above_the_base_and_only_when_enabled) {
  resetAll();
  lineUp(300);
  fire2.flicker = 0;
  fire2.shape = 0;
  // сравниваем кадры с искрами и без них при одной и той же фазе: различаются только светодиоды с искрой
  auto diff = [&](int a, int b) {
    int n = 0;
    for (uint16_t ph = 0; ph < 4000; ph += 16) {   // искры меняются раз в 16 единиц фазы
      for (int i = a; i < b; i++) {
        fire2.sparks = 255;
        CRGB with = fxColor(FX_FIRE2, i, 50, ph);
        fire2.sparks = 0;
        CRGB without = fxColor(FX_FIRE2, i, 50, ph);
        n += !(with == without);
      }
    }
    return n;
  };
  CHECK(diff(0, 150) > 20);        // верх и середина: искры есть
  CHECK_EQ(diff(260, 300), 0);     // у основания (Y больше) искр нет
}

TEST(fire2_shape_darkens_the_edges_and_flicker_changes_the_picture) {
  resetAll();
  cfg.ledAm = 41;
  for (int i = 0; i < 41; i++) { xy[i][0] = i * 6 + 5; xy[i][1] = 128; }
  recalcBounds();
  fire2.sparks = 0;
  fire2.flicker = 0;
  fire2.shape = 0;
  for (int f = 0; f < 5; f++) runEffect(FIRE2_EFF);
  int edgeFlat = sumRgb(0, 6) + sumRgb(35, 41), mid = sumRgb(17, 24);
  fire2.shape = 255;
  for (int f = 0; f < 5; f++) runEffect(FIRE2_EFF);
  int edgeShaped = sumRgb(0, 6) + sumRgb(35, 41);
  CHECK(edgeShaped < edgeFlat);
  CHECK(sumRgb(17, 24) >= mid - mid / 4);   // центр почти не пострадал
  fire2.shape = 0;
  // трепет добавляет мелкую неровность: разница соседних светодиодов за 30 кадров заметно больше, чем без него
  auto roughness = [&]() {
    int r = 0;
    for (int f = 0; f < 30; f++) {
      runEffect(FIRE2_EFF);
      for (int i = 0; i + 1 < 41; i++) r += abs((int)leds[i].r + leds[i].g + leds[i].b - (int)leds[i + 1].r - leds[i + 1].g - leds[i + 1].b);
    }
    return r;
  };
  fire2.flicker = 0;
  int calm = roughness();
  fire2.flicker = 255;
  int rough = roughness();
  CHECK(rough > calm);
}

TEST(fire2_survives_extreme_settings_and_zero_size_map) {
  resetAll();
  cfg.ledAm = LED_MAX;
  for (int i = 0; i < LED_MAX; i++) xy[i][0] = xy[i][1] = 77;
  recalcBounds();
  const int v[] = {0, 1, 255};
  for (int sh : v) for (int sp : v) for (int fl : v) for (int w = 0; w < FIRE2_LEVELS; w++) {
    fire2.shape = sh; fire2.sparks = sp; fire2.flicker = fl; fire2.col[w][1] = 255 - sh;
    fire2.e.scale = sh; fire2.e.speed = fl;
    for (int f = 0; f < 3; f++) runEffect(FIRE2_EFF);
  }
  CHECK(true);   // главное - без деления на ноль и выхода за массивы (ASan/UBSan)
}

// Шум Перлина устроен ячейками по 256 единиц. Если соседние ряды отстоят друг от друга почти на целую ячейку (схема «спираль»
// из 5 рядов через 50 единиц карты при масштабе 50), узор между рядами сдвигается почти на период и направление движения
// огня кажется случайным или обратным (стробоскопический эффект). Поэтому по вертикали шум должен идти чаще, чем раз на ячейку.
TEST(fire_noise_is_sampled_finely_enough_between_sparse_rows_and_moves_forward) {
  resetAll();
  const int rows[] = {30, 28, 26, 24, 12};
  int n = 0;
  for (int r : rows) n += r;
  cfg.ledAm = n;
  int idx = 0;
  for (int r = 0; r < 5; r++) {
    for (int i = 0; i < rows[r]; i++, idx++) {
      xy[idx][0] = 127 + (int)((i - (rows[r] - 1) / 2.0) * 8);
      xy[idx][1] = 20 + (4 - r) * 50;   // нижний ряд (N1) - наибольший Y
    }
  }
  recalcBounds();
  effsX[2].scale = 50;   // значение по умолчанию
  effsX[2].speed = 170;
  std::vector<std::array<int, 3>> frame1, frame2;
  std::vector<std::array<int, 3>>* sink = &frame1;
  noiseHook() = [&](uint16_t x, uint16_t y, uint16_t z) { sink->push_back({x, y, z}); };
  runEffect(NEW0 + 2);
  sink = &frame2;
  runEffect(NEW0 + 2);
  noiseHook() = nullptr;
  CHECK_EQ((int)frame1.size(), n);
  CHECK_EQ((int)frame2.size(), n);
  // координата шума по Y у первого светодиода каждого ряда: соседние ряды - не дальше половины ячейки (128 единиц)
  int first = 0;
  int prevY = -1;
  for (int r = 0; r < 5; r++) {
    int y = frame1[first][1];
    if (prevY >= 0) {
      int step = prevY - y;   // верхний ряд (меньший Y) имеет меньшую координату шума
      CHECK(step > 0 && step <= 128);
    }
    prevY = y;
    first += rows[r];
  }
  // со временем узор идёт вперёд: координата растёт (при скорости выше 128), и сдвиг за кадр мал по сравнению с шагом между рядами
  for (int i = 0; i < n; i += 17) {
    int d = frame2[i][1] - frame1[i][1];
    CHECK(d > 0 && d < 40);
  }
  // при скорости ниже 128 направление обратное (как и описано в подсказке)
  effsX[2].speed = 100;
  frame1.clear();
  frame2.clear();
  sink = &frame1;
  noiseHook() = [&](uint16_t x, uint16_t y, uint16_t z) { sink->push_back({x, y, z}); };
  runEffect(NEW0 + 2);
  sink = &frame2;
  runEffect(NEW0 + 2);
  noiseHook() = nullptr;
  CHECK(frame2[0][1] < frame1[0][1]);
}

TEST(twinkle_sparks_fade_out_and_scale_controls_density) {
  resetAll();
  lineUp(200);
  effsX[0].scale = 0;   // без новых искр: оставшееся гаснет
  for (auto& l : leds) l = CRGB(200, 200, 200);
  for (int f = 0; f < 80; f++) runEffect(NEW0);
  CHECK_EQ(sumRgb(0, 200), 0);

  auto litAfter = [&](byte scale) {
    for (auto& l : leds) l = CRGB();
    effsX[0].scale = scale;
    effsX[0].speed = 150;
    for (int f = 0; f < 200; f++) runEffect(NEW0);
    int lit = 0;
    for (int i = 0; i < 200; i++) lit += leds[i].r + leds[i].g + leds[i].b > 0;
    return lit;
  };
  int few = litAfter(20), many = litAfter(250);
  CHECK(many > few);
  CHECK(many <= 200);
}

TEST(new_effect_cross_fade_from_old_effect) {
  resetAll();
  lineUp(50);
  runEffect(1);   // обычный эффект
  for (int i = 0; i < 50; i++) leds[i] = CRGB(200, 200, 200);
  runEffect(NEW0 + 3);   // дыхание: на первом кадре цвет ещё близок к прежнему, а не рывок в тёмное
  CHECK(leds[10].r > 150 && leds[10].r < 200);
}

#include "test_web_cases.h"
#include "test_scene_cases.h"
#include "test_sched_cases.h"
#include "test_coords_cases.h"
#include "test_vcalib_cases.h"
#include "test_ota_cases.h"
#include "test_guard_cases.h"

int main() { return runAllTests(); }

TEST(aurora_native_green_and_pink) {
  resetAll();
  setLedAmount(100);
  for (int i=0; i<100; ++i) {
    xy[i][0] = (i%10)*28;
    xy[i][1] = (i/10)*28;
  }
  recalcBounds();
  const auto& effect = windowFx.fx[Aurora];
  for (int f=0; f<200; f+=5) {
    windowFrame(Aurora, effect.scale, 2*f*effect.speed, 0);
    int green=0, pink=0;
    for (int i=0; i<100; ++i) {
      const CRGB& c = leds[i];
      CHECK(c.b <= max(c.r,c.g));
      if (c.g > 100 && c.g > c.r*2) ++green;
      if (c.r > 80 && c.r > c.b && c.b > c.g) ++pink;
    }
    CHECK(green > pink);
    CHECK(pink > 0);
  }
}

TEST(window_geometry_and_extremes) {
  for (int n : {100,200}) {
    resetAll();
    setLedAmount(n);
    for (int i=0; i<n; ++i) {
      xy[i][0] = (i*79)&255;
      xy[i][1] = (i*117)&255;
    }
    xy[1][0] = xy[1][1] = 255;
    recalcBounds();
    for (int mode=0; mode<WINDOW_COUNT; ++mode) {
      for (int scale : {0,255}) {
        CRGB frame[200];
        windowFrame(mode,scale,0xffffffffu,0);
        memcpy(frame,leds,n*sizeof(CRGB));
        std::reverse(xy,xy+n);
        windowFrame(mode,scale,0xffffffffu,0);
        for (int i=0;i<n;++i) CHECK(!memcmp(&frame[n-i-1],&leds[i],sizeof(CRGB)));
        std::reverse(xy,xy+n);
        windowFrame(mode,scale,24000,0);
        CHECK(memcmp(frame,leds,n*sizeof(CRGB)) != 0);
        windowFx.fx[mode].speed = scale;
        runEffect(WINDOW_FIRST+mode);
      }
    }
  }
}

TEST(window_static_low_brightness_and_limit) {
  resetAll();
  lineUp(100);
  pwr.maxMa = 1800;
  cfg.bright = 7;
  windowFx.fx[Bulbs].speed = 0;
  for (int f=0;f<30;++f) runEffect(WINDOW_FIRST+Bulbs);
  CRGB frame[100];
  memcpy(frame,leds,sizeof(frame));
  for (int f=0;f<100;++f) {
    runEffect(WINDOW_FIRST+Bulbs);
    CHECK_EQ(stripObj.shown.back(),7);
    CHECK(!memcmp(frame,leds,sizeof(frame)));
  }
  for (int i=0;i<100;++i) leds[i]=CRGB(255,255,255);
  byte limit = limitedBright(255);
  CHECK(limit < 255);
  CHECK_EQ(limitedBright(255),limit);
}

TEST(window_web_switch_scene_and_legacy_extra) {
  resetAll();
  webReady();
  pwr.maxMa = 1800;
  for (int i=0;i<WINDOW_FIRST;++i) effAt(i).fav=false;
  for (auto& e:windowFx.fx) CHECK(!e.fav);
  CHECK_EQ(webPost("/api/effect",{{"n","37"},{"show","1"},{"fav","1"},{"speed","17"}}).code,200);
  CHECK_EQ(curEff,37);
  CHECK(EEwindow.updates>0);
  curEff=0;
  cfg.rndCh=false;
  switchEff();
  CHECK_EQ(curEff,37);
  CHECK(sceneSave(0,"Окно",false));
  CHECK_EQ(scenes[0].curEff,0);
  curEff=2;
  windowFx=WindowSettings();
  scenesLoad();
  CHECK(sceneLoad(0));
  CHECK_EQ(curEff,37);
  CHECK_EQ(effAt(37).speed,17);
  CHECK_EQ(pwr.maxMa,1800);
  // Прежнее дополнение GX без настроек окна
  Fire2 old;
  old.shape=19;
  uint16_t a=1,b=0;
  fletcherAdd(a,b,(const byte*)&old,sizeof(old));
  SceneExtraHeader h={{'G','X'},1,0,sizeof(old),0,0,(uint16_t)((b<<8)|a)};
  LittleFS.files["/x0.bin"]=std::string((char*)&h,sizeof(h))+std::string((char*)&old,sizeof(old));
  CHECK(sceneLoad(0));
  CHECK_EQ(fire2.shape,19);
  CHECK_EQ(effAt(37).speed,17);
}

TEST(studio_web_atomic_and_manual_memory) {
  resetAll();
  for (const Args& arg : std::vector<Args>{
      {{"preset","13"}}, {{"smooth","256"}}, {{"param1","-1"}}, {{"param2","bad"}},
      {{"palette","fff000"}}, {{"palette","abcdef12345z"}}, {{"palette",std::string(54,'a')}}}) {
    Args params=arg;
    params["n"]="29";
    params["show"]="1";
    params["scale"]="11";
    CHECK_EQ(webPost("/api/effect",params).code,400);
    CHECK_EQ(effAt(29).scale,110);
    CHECK_EQ(curEff,0);
    CHECK_EQ(EEstyles.updates,0);
  }
  CHECK_EQ(webPost("/api/effect",{{"n","28"},{"preset","1"}}).code,400);
  const std::string hex="ff0000ffff0000ff0000ffffff00ff0000ff000000ffffff";
  Resp res=webPost("/api/effect",{{"n","0"},{"palette",hex},{"preset","12"},{"param1","0"},{"param2","255"}});
  CHECK_EQ(res.code,200);
  CHECK_EQ(styles[0].count,8);
  CHECK_EQ(jnum(res,"param1"),0);
  CHECK_EQ(jnum(res,"param2"),255);
  CHECK(res.body.find(hex)!=std::string::npos);
  CHECK(EEstyles.updates>0);
  for (int p=0;p<=12;++p) {
    res=webPost("/api/effect",{{"n","0"},{"preset",std::to_string(p)}});
    CHECK_EQ(jnum(res,"preset"),p);
    CHECK(res.body.find(hex)!=std::string::npos);
    CHECK_EQ(styles[1].preset,0);
  }
}

TEST(studio_palette_interpolation_and_cycle) {
  resetAll();
  for (int n : {0,11,29}) {
    CHECK_EQ(webPost("/api/effect",{{"n",std::to_string(n)},{"preset","12"},{"palette","ff00000000ff"}}).code,200);
    CHECK(styledColor(n,0,0)==CRGB(255,0,0));
    CHECK(styledColor(n,n==0?128:255,0)==CRGB(0,0,255));
    int mid=n==0?64:128;
    CRGB c=styledColor(n,mid,0);
    CHECK(c.r>=126 && c.r<=129 && c.b>=126 && c.b<=129);
    styleAt(n).smooth=0;
    for (int i=0;i<256;++i) {
      c=styledColor(n,i,0);
      CHECK(c==CRGB(255,0,0) || c==CRGB(0,0,255));
    }
  }
}

TEST(studio_all_modes_use_selected_colors) {
  resetAll();
  setLedAmount(200);
  for (int i=0;i<200;++i) {
    xy[i][0]=(i*57)&255;
    xy[i][1]=(i*31)&255;
  }
  recalcBounds();
  for (int n=0;n<LIGHT_FIRST;++n) {
    if (n==FIRE2_EFF) continue;  // отдельный тест шести уровней
    CHECK_EQ(webPost("/api/effect",{{"n",std::to_string(n)},{"preset","12"},{"palette","0000ff0000ff"}}).code,200);
    for (int k : {0,128,255}) {
      styleAt(n).a=k;
      styleAt(n).b=255-k;
      styleAt(n).smooth=k;
      for (int f=0;f<32;++f) runEffect(n);
      for (int i=0;i<200;++i) CHECK(leds[i].r==0 && leds[i].g==0);
      if (k==128) CHECK(sumRgb(0,200)>0);
    }
  }
}

TEST(studio_scene_roundtrip_and_corruption) {
  resetAll();
  sceneMapSetup(200);
  curEff=35;
  pwr.maxMa=1800;
  styles[0].preset=7;
  styles[35].a=45;
  styles[35].preset=12;
  styles[35].rgb[0][0]=42;
  CHECK(sceneSave(0,"Салют",true));
  std::string saved=LittleFS.files["/x0.bin"];
  LittleFS.files["/x0.bin"][sizeof(SceneExtraHeader)+sizeof(SceneWindow)+10]^=1;
  styles[0].preset=0;
  styles[35]=FxStyle();
  CHECK(sceneLoad(0));
  CHECK_EQ(styles[0].preset,0);
  CHECK_EQ(styles[35].a,128);
  LittleFS.files["/x0.bin"]=saved;
  scenesLoad();
  cfg.ledAm=10;
  CHECK(sceneLoad(0));
  CHECK_EQ(curEff,35);
  CHECK_EQ(styles[0].preset,7);
  CHECK_EQ(styles[35].a,45);
  CHECK_EQ(styles[35].rgb[0][0],42);
  CHECK_EQ(cfg.ledAm,200);
  CHECK_EQ(pwr.maxMa,1800);
  // Сцена 1.5 с прежним расширением и картой без блока палитр.
  saved.erase(sizeof(SceneExtraHeader)+sizeof(SceneWindow),sizeof(styles)+sizeof(evening)+sizeof(customFx)+sizeof(lighting));
  SceneExtraHeader h;
  memcpy(&h,saved.data(),sizeof(h));
  h.flags=SCENE_X_MAP;
  uint16_t a=1,b=0;
  fletcherAdd(a,b,(const byte*)saved.data()+sizeof(h),saved.size()-sizeof(h));
  h.sum=(b<<8)|a;
  memcpy(&saved[0],&h,sizeof(h));
  LittleFS.files["/x0.bin"]=saved;
  styles[35].a=99;
  cfg.ledAm=10;
  CHECK(sceneLoad(0));
  CHECK_EQ(styles[35].a,99);
  CHECK_EQ(cfg.ledAm,200);
}

TEST(evening_xy_order_speed_and_controls) {
  for (int count : {100,200}) {
    resetAll();
    setLedAmount(count);
    for (int i=0;i<count;++i) {
      xy[i][0]=i*79;
      xy[i][1]=i*133;
    }
    xy[1][0]=xy[1][1]=255;
    recalcBounds();
    for (int n=EVENING_FIRST;n<CUSTOM_FIRST;++n) {
      CRGB frame[200];
      eveningFrame(n,110,19000,0);
      memcpy(frame,leds,count*sizeof(CRGB));
      std::reverse(xy,xy+count);
      eveningFrame(n,110,19000,0);
      for (int i=0;i<count;++i) CHECK(frame[i]==leds[count-1-i]);
      std::reverse(xy,xy+count);
      eveningFrame(n,110,34000,0);
      CHECK(memcmp(frame,leds,count*sizeof(CRGB))!=0);
      for (int control=0; control<3; ++control) {
        bool changed=false;
        for (int phase : {2000,11000,26500,48500,62000}) {
          styleAt(n)=FxStyle();
          eveningFrame(n,110,phase,0);
          memcpy(frame,leds,count*sizeof(CRGB));
          if (control==0) styleAt(n).a=0;
          if (control==1) styleAt(n).b=0;
          eveningFrame(n,control==2 ? 0 : 110,phase,0);
          changed |= memcmp(frame,leds,count*sizeof(CRGB))!=0;
        }
        CHECK(changed);
      }
      for (int value : {0,255}) {
        styleAt(n).a=styleAt(n).b=value;
        eveningFrame(n,value,0xffffffffu,0);
        effAt(n).speed=value;
        for (int f=0;f<30;++f) runEffect(n);
        memcpy(frame,leds,count*sizeof(CRGB));
        for (int f=0;f<30;++f) runEffect(n);
        if (!value) CHECK(!memcmp(frame,leds,count*sizeof(CRGB)));
      }
    }
  }
}

TEST(evening_collapsed_map_and_rebuild) {
  resetAll();
  for (int count : {1,100,200,1000}) {
    setLedAmount(count);
    for (int i=0;i<count;++i) xy[i][0]=xy[i][1]=255;
    recalcBounds();
    for (int n=EVENING_FIRST;n<CUSTOM_FIRST;++n) {
      eveningFrame(n,255,0xffffffffu,0);
      for (int i=1;i<count;++i) CHECK(leds[i]==leds[0]);
    }
  }
  SkyTree tree;
  tree.prepare();
  CHECK_EQ(tree.longest,1);
  lineUp(100);
  tree.prepare();
  CHECK(tree.longest>1);
}

TEST(evening_api_scene_and_previous_version) {
  resetAll();
  sceneMapSetup(100);
  pwr.maxMa=1800;
  for (int i=0;i<EVENING_FIRST;++i) effAt(i).fav=false;
  for (const auto& e:evening.fx) CHECK(!e.fav);
  CHECK_EQ(webPost("/api/effect",{{"n","47"},{"show","1"},{"speed","45"},{"scale","197"},
      {"fav","1"},{"palette","30405088ddff"},{"preset","12"},{"param2","15"}}).code,200);
  CHECK_EQ(curEff,47);
  CHECK(EEevening.updates>0);
  curEff=0;
  switchEff();
  CHECK_EQ(curEff,47);
  styles[0].a=34;
  CHECK(sceneSave(0,"Сеть",true));
  evening=EveningSettings();
  curEff=1;
  cfg.ledAm=10;
  scenesLoad();
  CHECK(sceneLoad(0));
  CHECK_EQ(curEff,47);
  CHECK_EQ(effAt(47).scale,197);
  CHECK_EQ(effAt(47).speed,45);
  CHECK_EQ(styleAt(47).rgb[1][1],0xdd);
  CHECK_EQ(styleAt(47).b,15);
  CHECK_EQ(cfg.ledAm,100);
  CHECK_EQ(pwr.maxMa,1800);
  // Сформировать дополнение GX 1.6 с прежней картой и палитрами.
  auto& bytes=LittleFS.files["/x0.bin"];
  SceneExtraHeader h;
  memcpy(&h,bytes.data(),sizeof(h));
  bytes.erase(sizeof(h)+sizeof(SceneWindow)+sizeof(styles),sizeof(evening)+sizeof(customFx)+sizeof(lighting));
  bytes[sizeof(h)+sizeof(SceneWindow)-1]=35;
  h.flags=SCENE_X_MAP|SCENE_X_STYLES;
  uint16_t a=1,b=0;
  fletcherAdd(a,b,(const byte*)bytes.data()+sizeof(h),bytes.size()-sizeof(h));
  h.sum=(b<<8)|a;
  memcpy(&bytes[0],&h,sizeof(h));
  styleAt(47).b=222;
  styles[0].a=11;
  cfg.ledAm=10;
  CHECK(sceneLoad(0));
  CHECK_EQ(curEff,35);
  CHECK_EQ(cfg.ledAm,100);
  CHECK_EQ(styles[0].a,34);
  CHECK_EQ(styleAt(47).b,222);
}

TEST(custom_slots_and_reset_scopes) {
  resetAll();
  sceneMapSetup(100);
  pwr.maxMa=1800;
  cfg.bright=127;
  cfg.power=false;
  setAutoSwitch(true);
  setOffTimer(true);
  setPeriod(8);
  setOffMinutes(15);
  CHECK_EQ(webPost("/api/reset",{{"scope","bad"}}).code,400);
  CHECK_EQ(webPost("/api/reset",{{"scope","effect"}}).code,400);
  CHECK_EQ(webPost("/api/effect",{{"n","48"},{"scale","209"},{"palette","123456789abc"}}).code,200);
  CHECK_EQ(webPost("/api/effect",{{"n","49"},{"show","1"},{"speed","20"},{"fav","1"}}).code,200);
  CHECK_EQ(effAt(0).scale,50);
  CHECK_EQ(effAt(11).speed,150);
  CHECK_EQ(styleAt(48).preset,12);
  CHECK_EQ(styleAt(49).rgb[0][0],255);
  CHECK(EEcustom.updates>0);
  CHECK(sceneSave(0,"Тест",true));
  CHECK_EQ(webPost("/api/reset",{{"scope","settings"}}).code,200);
  CHECK(!cfg.power && !cfg.autoCh && !cfg.turnOff);
  CHECK_EQ(cfg.offTmr,60);
  CHECK_EQ(cfg.prdCh,1);
  CHECK_EQ(cfg.bright,100);
  CHECK_EQ(cfg.ledAm,100);
  CHECK_EQ(pwr.maxMa,1800);
  CHECK_EQ(effAt(48).scale,209);
  effAt(25).fav=false;
  effAt(25).scale=234;
  effAt(25).speed=10;
  styleAt(25).b=18;
  CHECK_EQ(webPost("/api/reset",{{"scope","effect"},{"n","25"}}).code,200);
  CHECK_EQ(effAt(25).scale,10);
  CHECK_EQ(effAt(25).speed,140);
  CHECK_EQ(styleAt(25).b,128);
  CHECK(!effAt(25).fav);
  CHECK_EQ(effAt(49).speed,20);
  fire2.sparks=0;
  evening.fx[0].speed=2;
  cfg.bright=126;
  CHECK_EQ(webPost("/api/reset",{{"scope","effects"}}).code,200);
  CHECK_EQ(cfg.bright,126);
  CHECK_EQ(fire2.sparks,80);
  CHECK_EQ(effAt(38).speed,96);
  CHECK(effAt(25).fav && !effAt(49).fav);
  CHECK_EQ(effAt(48).scale,50);
  curEff=0;
  scenesLoad();
  CHECK(sceneLoad(0));
  CHECK_EQ(curEff,49);
  CHECK_EQ(effAt(49).speed,20);
  CHECK_EQ(styleAt(48).rgb[0][0],0x12);
  CHECK_EQ(effAt(48).scale,209);
  // Сцена 1.7 не должна менять пользовательские варианты.
  auto& bytes=LittleFS.files["/x0.bin"];
  SceneExtraHeader h;
  memcpy(&h,bytes.data(),sizeof(h));
  bytes.erase(sizeof(h)+sizeof(SceneWindow)+sizeof(styles)+sizeof(evening),sizeof(customFx)+sizeof(lighting));
  bytes[sizeof(h)+sizeof(SceneWindow)-1]=47;
  h.flags &= ~(SCENE_X_CUSTOM | SCENE_X_LIGHT);
  uint16_t a=1,b=0;
  fletcherAdd(a,b,(const byte*)bytes.data()+sizeof(h),bytes.size()-sizeof(h));
  h.sum=(b<<8)|a;
  memcpy(&bytes[0],&h,sizeof(h));
  effAt(48).scale=33;
  cfg.ledAm=10;
  CHECK(sceneLoad(0));
  CHECK_EQ(curEff,47);
  CHECK_EQ(cfg.ledAm,100);
  CHECK_EQ(effAt(48).scale,33);
}

TEST(light_modes_static_and_saved) {
  resetAll();
  sceneMapSetup(100);
  CHECK_EQ(EFFECT_COUNT,54);
  for (byte n=50; n<54; ++n) {
    CHECK(!effAt(n).fav);
    runEffect(n);
    CRGB c = leds[0];
    CHECK(c.r > 0 && c.g > 0);
    if (n == 53) CHECK(c.r <= 40 && c.g <= 10);
    if (n == 52) CHECK(c.b > c.r);
    for (int k=0;k<32;++k) runEffect(n);
    for (int i=0;i<100;++i) {
      CHECK_EQ(leds[i].r,c.r);
      CHECK_EQ(leds[i].g,c.g);
      CHECK_EQ(leds[i].b,c.b);
    }
    CHECK_EQ(webPost("/api/effect",{{"n",std::to_string(n)},{"preset","12"}}).code,400);
  }
  curEff = 53;
  effAt(53).scale=121;
  CHECK(sceneSave(0,"Ночь",true));
  effAt(53).scale=255;
  curEff=0;
  CHECK(sceneLoad(0));
  CHECK_EQ(curEff,53);
  CHECK_EQ(effAt(53).scale,121);
}

TEST(light_load_scene_from_110) {
  resetAll();
  sceneMapSetup(100);
  curEff = 49;
  effAt(49).speed = 77;
  CHECK(sceneSave(0,"Шум",true));
  auto& bytes = LittleFS.files["/x0.bin"];
  SceneExtraHeader h;
  memcpy(&h,bytes.data(),sizeof(h));
  bytes.erase(sizeof(h)+sizeof(SceneWindow)+sizeof(styles)+sizeof(evening)+sizeof(customFx),sizeof(lighting));
  h.flags &= ~SCENE_X_LIGHT;
  uint16_t a=1,b=0;
  fletcherAdd(a,b,(const byte*)bytes.data()+sizeof(h),bytes.size()-sizeof(h));
  h.sum=(b<<8)|a;
  memcpy(&bytes[0],&h,sizeof(h));
  effAt(53).scale=45;
  effAt(49).speed=10;
  cfg.ledAm=10;
  curEff=53;
  CHECK(sceneLoad(0));
  CHECK_EQ(curEff,49);
  CHECK_EQ(effAt(49).speed,77);
  CHECK_EQ(effAt(53).scale,45);
  CHECK_EQ(cfg.ledAm,100);
}

TEST(light_mdns_instance_and_conflict) {
  resetAll();
  webBegin();
  CHECK(MDNS.name=="gyvertwink");
  CHECK(MDNS.instance=="gyvertwink-123abc._http._tcp.local.:80");
  CHECK(MDNS.probe);
  MDNS.probe("gyvertwink.local",false);
  CHECK(MDNS.name=="gyvertwink-123abc");
  CHECK(webGet("/api/state").body.find("\"id\":\"123abc\"")!=std::string::npos);
}
