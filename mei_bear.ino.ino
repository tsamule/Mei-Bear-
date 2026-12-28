#include <LiquidCrystal_I2C.h>
#include <RTClib.h>
#include <EEPROM.h>

LiquidCrystal_I2C lcd(0x27, 20, 4);

RTC_DS3231 rtc;
DateTime firstDay(2026, 11, 25);

const int NIGHT_STARTS = 0;
const int MORNING_STARTS = 8;
const int MORNING_ENDS = 12;

const char* messages[][3] = {
  {"Hi Mei Ling!", "I missed you"},
  {"Merry Christmas", "1 month today!"},
  {"The doctor said", "im very sick", ":("},
  {"the only cure", "is a besito", "from you"},
  {"Im gonna hold", "your hand when", "I tell you this"},
  {"Idk I just", "wanted to hold", "your hand"},
  {"Dont let go", "this is how i", "charge"},
  {"Mm you're sweet", "like honey :P"},
  {"I got that dog", "in me"},
  {"and he wants to", "go on a long", "walk with you"},
  {"Are you wifi?", "I'm feeling a", "connection"},
  {"Almost crashed", "looking at your", "smile again"},
  {"Are you a", "resistor? Ohm", "my goodness"},
};
const int messageCount = sizeof(messages) / sizeof(messages[0]);

byte body[6][8] = {
  {14, 31, 17, 17, 31, 31, 15, 31},
  {14, 31, 17, 17, 31, 31, 30, 31},
  { 0,  0,  0, 31, 31, 31, 31, 31},
  {31, 31, 31, 31, 31, 31, 31, 31},
  {31, 31, 31, 31, 31, 31, 15,  3},
  {31, 31, 31, 31, 31, 31, 30, 24},
};

enum { SLEEPING, HAPPY, BLINKING, COLD };
byte faces[4][3][8] = {
  {{31, 31, 31, 14, 17, 31, 31, 31},
   {28, 30, 31, 28, 31, 31, 31, 31},
   { 7, 15, 31,  7, 31, 31, 31, 31}},

  {{31, 31, 27, 21, 14, 31, 31, 31},
   {28, 30, 31, 15, 16, 31, 31, 31},
   { 7, 15, 31, 30,  1, 31, 31, 31}},

  {{31, 17, 17, 17, 31, 31, 31, 31},
   {28, 30, 31, 15, 16, 31, 31, 31},
   { 7, 15, 31, 30,  1, 31, 31, 31}},

  {{31, 31, 17, 17, 31, 31, 31, 31},
   {28, 30, 31, 26, 21, 31, 31, 31},
   { 7, 15, 31, 21, 11, 31, 31, 31}},
};

float room;
bool awake = false;
bool cold = false;
bool clockWorks = false;
int nextMessage = 0;
int lastGreeting = -1;
unsigned long lastChange = 0;
unsigned long wokeAt = 0;

float readTemp() {
  long total = 0;
  for (int i = 0; i < 32; i++) total += analogRead(A0);
  float volts = total / 32.0 / 16384.0 * analogReference();
  float celsius = volts * 100;
  return celsius * 1.8 + 32;
}

void drawBear(int face, int column) {
  lcd.createChar(3, faces[face][0]);
  lcd.createChar(6, faces[face][1]);
  lcd.createChar(7, faces[face][2]);
  const byte bear[3][4] = {
    {  0, 2, 2,   1},
    {255, 3, 3, 255},
    {  4, 6, 7,   5},
  };
  for (int line = 0; line < 3; line++) {
    lcd.setCursor(0, line);
    if (column == 1) lcd.print(" ");
    for (int i = 0; i < 4; i++) lcd.write(bear[line][i]);
    if (column == 0) lcd.print(" ");
  }
}

void printLine(const char* text, int column, int line, int width) {
  lcd.setCursor(column, line);
  int length = text ? strlen(text) : 0;
  for (int i = 0; i < width; i++) lcd.write(i < length ? text[i] : ' ');
}

void say(const char* top, const char* middle, const char* bottom) {
  printLine(top, 5, 0, 15);
  printLine(middle, 5, 1, 15);
  printLine(bottom, 5, 2, 15);
}

bool isSummerTime(DateTime t) {
  if (t.month() < 3 || t.month() > 11) return false;
  if (t.month() > 3 && t.month() < 11) return true;
  int firstSunday = 1 + (7 - DateTime(t.year(), t.month(), 1).dayOfTheWeek()) % 7;
  if (t.month() == 3) return !(t < DateTime(t.year(), 3, firstSunday + 7, 2, 0, 0));
  return t < DateTime(t.year(), 11, firstSunday, 1, 0, 0);
}

DateTime localTime() {
  DateTime t = rtc.now();
  return isSummerTime(t) ? t + TimeSpan(3600) : t;
}

void showTogether() {
  if (!clockWorks) return;
  DateTime today = localTime();
  int months = (today.year() - firstDay.year()) * 12 + today.month() - firstDay.month();
  int days = today.day() - firstDay.day();
  if (days < 0) {
    months--;
    int lastMonth = today.month() == 1 ? 12 : today.month() - 1;
    int lastYear = today.month() == 1 ? today.year() - 1 : today.year();
    days = (today - DateTime(lastYear, lastMonth, firstDay.day())).days();
  }
  const char* dayWord = days == 1 ? "day" : "days";
  const char* monthWord = months == 1 ? "month" : "months";
  if ((months > 1 && days > 9) || months > 9) monthWord = "mos";
  char text[40];
  if (months == 0) snprintf(text, sizeof(text), "%d %s together", days, dayWord);
  else if (days == 0) snprintf(text, sizeof(text), "%d %s together", months, monthWord);
  else snprintf(text, sizeof(text), "%d %s & %d %s tg", months, monthWord, days, dayWord);
  if (strlen(text) <= 17) strcat(text, " <3");
  int space = (20 - strlen(text)) / 2;
  printLine("", 0, 3, space);
  printLine(text, space, 3, 20 - space);
}

enum { NO_GREETING, GOOD_NIGHT, GOOD_MORNING };
int currentGreeting() {
  if (!clockWorks) return NO_GREETING;
  int hour = localTime().hour();
  if (hour >= NIGHT_STARTS && hour < MORNING_STARTS) return GOOD_NIGHT;
  if (hour >= MORNING_STARTS && hour < MORNING_ENDS) return GOOD_MORNING;
  return NO_GREETING;
}

void saySleeping(int greeting) {
  if (greeting == GOOD_NIGHT) say("Good night :)", "Mei Ling!", "te amo mwah");
  else if (greeting == GOOD_MORNING) say("Good morning :D", "Mei Ling!", "sleep lil more?");
  else say("", "zzz hold me", "");
}

void setup() {
  Serial.begin(9600);
  lcd.init();
  lcd.backlight();
  for (int i = 0; i < 6; i++) lcd.createChar(i, body[i]);
  clockWorks = rtc.begin();
  DateTime uploaded(F(__DATE__), F(__TIME__));
  uint32_t lastUpload;
  EEPROM.get(0, lastUpload);
  if (clockWorks && (rtc.lostPower() || lastUpload != uploaded.unixtime())) {
    DateTime winter = uploaded - TimeSpan(3600);
    rtc.adjust(isSummerTime(winter) ? winter : uploaded);
    EEPROM.put(0, uploaded.unixtime());
  }
  analogReadResolution(14);
  analogReference(AR_INTERNAL);
  analogRead(A0);
  delay(100);
  room = readTemp();
}

void loop() {
  float temp = readTemp();
  Serial.println(temp);
  bool warm = temp > room + (awake ? 0.7 : 1.5);
  if (warm && !awake) wokeAt = millis();
  if (warm && millis() - wokeAt > 180000) {
    room = temp;
    warm = false;
  }
  bool nowCold = !warm && temp < room - (cold ? 2 : 4);
  if (warm && (!awake || millis() - lastChange > 5000)) {
    say(messages[nextMessage][0], messages[nextMessage][1], messages[nextMessage][2]);
    nextMessage = (nextMessage + 1) % messageCount;
    lastChange = millis();
  }
  if (nowCold && !cold) say("Brrr, so cold", "I need you", "to warm me up");
  int greeting = currentGreeting();
  if (!warm && !nowCold && (awake || cold || greeting != lastGreeting)) saySleeping(greeting);
  if (warm) drawBear(millis() % 2000 < 1400 ? HAPPY : BLINKING, 0);
  else if (nowCold) drawBear(COLD, millis() / 200 % 2);
  else drawBear(SLEEPING, 0);
  showTogether();
  if (!warm) room += (temp - room) * (temp > room ? 0.0002 : 0.002);
  awake = warm;
  cold = nowCold;
  lastGreeting = greeting;
  delay(200);
}