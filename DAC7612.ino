/*

 Maded by Kamil'ka

 Тестер для микросхемы ЦАП DAC7612 на Arduino Mega
 Управление осуществляется через Serial Monitor.

 Подключение DAC7612 к Arduino Nano:
 - CLK -> D13
 - SDI -> D12
 - nCS -> D10
 - nLOADDACS -> D9
 - VDD -> 5V
 - GND -> GND
 - DACx_OUT -> A0

*/
#include <Adafruit_ADS1X15.h>
Adafruit_ADS1115 ads;  /* Use this for the 16-bit version */

// --- Пины для программного SPI ---
#define CLK_PIN 13  // Serial Clock
#define SDI_PIN 12  // Data In
#define nCS_PIN 10  // nCS (Chip Select)
#define nLOADDACS 9

// --- Пин для чтения данных с ЦАП ---
//#define ADC_PIN A0  // Аналоговый вход для чтения выхода ЦАП

// --- Константы для AD5317 ---
// Адреса ЦАП (биты A1, A0)
const uint16_t DAC_A = 0b10;
const uint16_t DAC_B = 0b11;

void setup() {
  // Инициализация последовательного порта для общения с пользователем
  Serial.begin(115200);
  while (!Serial) {
    ;  // Ожидание подключения к последовательному порту
  }
  // Настройка пинов как выходов
  pinMode(CLK_PIN, OUTPUT);
  pinMode(SDI_PIN, OUTPUT);
  pinMode(nCS_PIN, OUTPUT);
  pinMode(nLOADDACS, OUTPUT);
  // Начальное состояние пинов
  digitalWrite(CLK_PIN, LOW);
  digitalWrite(nCS_PIN, HIGH);  // nCS неактивен
  digitalWrite(nLOADDACS, HIGH);
  ads.setGain(GAIN_ONE);        // 1x gain   +/- 4.096V  1 bit = 2mV      0.125mV
  if (!ads.begin()) {
    Serial.println("Failed to initialize ADS.");
    while (1);
  }
  // Вывод приветственного сообщения и инструкций
  printWelcomeMessage();
}

void loop() {
  // Проверка, есть ли данные в последовательном порту
  if (Serial.available() > 0) {
    // Чтение команды от пользователя
    String command = Serial.readStringUntil('\n');
    command.trim();  // Удаление пробелов и символов новой строки
    // Парсинг команды
    parseCommand(command);
  }
}

/**

* @brief Отправляет 16-битное слово данных на AD5317 через программный SPI.
* @param data 16-битное слово для отправки.
*/
void sendSpiData(uint16_t data) {
  // 1. Установить nCS в LOW для начала передачи
  digitalWrite(nCS_PIN, LOW);
  // 2. Отправить 14 бит данных, начиная со старшего (MSB)
  for (int i = 15; i >= 2; i--) {
    // Установить пин данных в соответствии с текущим битом
    digitalWrite(SDI_PIN, (data >> i) & 0x01);
    // Импульс на CLK для сдвига бита
    digitalWrite(CLK_PIN, HIGH);
    digitalWrite(CLK_PIN, LOW);
  }
  // 3. Установить nCS в HIGH для завершения передачи
  digitalWrite(nCS_PIN, HIGH);
}

/**
* @brief Обновляет значение на выходе одного из ЦАП.
* @param dacAddress Адрес ЦАП (DAC_A, DAC_B).
* @param value 12-битное значение (0-4095).
*/
void updateDac(uint16_t dacAddress, uint16_t value) {
  // Проверка, что значение находится в допустимом диапазоне 12 бит
  if (value > 4095) {
    value = 4095;
  }

  // --- Формирование 16-битного управляющего слова ---
  // | A1 | A0 | D11 | D10 | D9 | D8 | D7 | D6 | D5 | D4 | D3 | D2 | D1 | D0 | X | X |
  // | 15 | 14 | 13 | 12 | 11 | 10 | 9 | 8 | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
  uint16_t commandWord = 0;
  // Установка адреса ЦАП (биты 15, 14)
  commandWord |= (dacAddress << 14);
  // Установка 12-битного значения данных (биты 13-2)
  // Данные должны быть сдвинуты на 2 бита влево, т.к. младшие 2 бита не используются.
  commandWord |= (value << 2);
  // Отправка сформированного слова на микросхему
  sendSpiData(commandWord);
  digitalWrite(nLOADDACS, LOW);
  delayMicroseconds(1);
  digitalWrite(nLOADDACS, HIGH);
}



/**
* @brief Сбрасывает все выходы ЦАП.
* Подает короткий импульс низкого уровня на пин CLR.
*/
void resetDac() {
  Serial.println("Сброс ЦАП...");
  digitalWrite(nLOADDACS, HIGH);
  sendSpiData(0);
  digitalWrite(nLOADDACS, LOW);
  delayMicroseconds(1);
  digitalWrite(nLOADDACS, HIGH);
  Serial.println("Сброс завершен.");
}



/**
* @brief Запускает тест переходной характеристики для указанного канала.
* @param dacAddress Адрес тестируемого ЦАП.
* @param gain Настройка усиления для теста.
*/
void runTransientTest(uint16_t dacAddress) {
  char channelChar;
  switch (dacAddress) {
    case DAC_A:
      channelChar = 'A';
      break;
    case DAC_B:
      channelChar = 'B';
      break;
    default:
      channelChar = '?';
      break;
  }

  Serial.println();
  Serial.print("Запуск теста переходной характеристики для канала ");
  Serial.print(channelChar);
  Serial.print(" Подключите выход ЦАП '");
  Serial.print(channelChar);
  Serial.print("' к аналоговому входу A0");
  Serial.println(" Тест начнется через 3 секунды. Отправьте любой символ для отмены.");

  delay(3000);
  if (Serial.available() > 0) {
    Serial.readString();  // Очистить буфер
    Serial.println("Тест отменен пользователем.");
    return;
  }

  Serial.println("\n--- Результаты теста ---");
  // Используем \t для форматирования столбцов
  Serial.println("Код ЦАП\t| Ожидаемое U (мВ)\t| Значение АЦП A\t| Измеренное U (мВ) A\t| Значение АЦП B\t| Измеренное U (мВ) B");
  Serial.println("-------------------------------------------------------------------------");

  // Опорное напряжение 5В = 5000 мВ
  const float V_FS = 4095.0;
  for (int code = 0; code <= 4095; code++) {
    // 1. Установить значение на ЦАП
    updateDac(dacAddress, code);
    // 2. Дать выходу время на установку
    delay(5);  // 2 мс должно быть достаточно для стабилизации
    // 3. Считать значение с АЦП
    //int adcValue = analogRead(ADC_PIN);
  int16_t adc0, adc1;
  float mvolts0, mvolts1;

  adc0 = ads.readADC_SingleEnded(0);
  adc1 = ads.readADC_SingleEnded(1);

  mvolts0 = 1000.0*ads.computeVolts(adc0);
  mvolts1 = 1000.0*ads.computeVolts(adc1);
  
    // 4. Расчеты напряжений
    float expectedVoltage = (V_FS / 4095.0) * code;
    // Ограничим ожидаемое напряжение реальным максимумом (VDD)
    if (expectedVoltage > V_FS) {
      expectedVoltage = V_FS;
    }
    //float measuredVoltage = (V_FS / 1023.0) * adcValue;
    // 5. Вывод строки таблицы
    Serial.print(code);
    Serial.print("\t| ");
    Serial.print((int)expectedVoltage);
    Serial.print("\t\t\t| ");
    Serial.print(adc0);
    Serial.print("\t\t| ");
    Serial.print((int)mvolts0);
    Serial.print("\t\t\t| ");
    Serial.print(adc1);
    Serial.print("\t\t| ");
    Serial.println((int)mvolts1);
    // Проверка на прерывание теста пользователем
    if (Serial.available() > 0) {
      Serial.readString();  // Считываем и очищаем буфер
      Serial.println("\n--- Тест прерван пользователем ---");
      return;
    }
  }
  Serial.println("--- Тест завершен ---");
}

/**
* @brief Разбирает команду, полученную из Serial порта.
* @param cmd Строка с командой.
*/
void parseCommand(String cmd) {
  cmd.toUpperCase();  // Переводим команду в верхний регистр для удобства
  // Обработка специальных команд
  if (cmd == "R") {
    resetDac();
    return;
  }
  if (cmd == "H" || cmd == "?") {
    printHelp();
    return;
  }

  // --- Обработка команды теста ---
  if (cmd.startsWith("T")) {
    if (cmd.length() < 2) {
      Serial.println("Ошибка: Укажите канал для теста (например, TA, TB).");
      return;
    }
    char channelChar = cmd.charAt(1);
    uint16_t dacAddress;
    switch (channelChar) {
      case 'A':
        dacAddress = DAC_A;
        break;
      case 'B':
        dacAddress = DAC_B;
        break;
      default:
        Serial.println("Ошибка: Неверный канал. Используйте A или B.");
        return;
    }
    runTransientTest(dacAddress);
    return;  // Выходим после выполнения теста
  }


  // --- Разбор основной команды установки значения ---
  String commandPart = cmd;
  if (commandPart.length() < 2) {
    Serial.println("Ошибка: Слишком короткая команда.");
    printHelp();
    return;
  }

  // Определяем канал
  char channelChar = commandPart.charAt(0);
  uint16_t dacAddress;

  switch (channelChar) {
    case 'A':
      dacAddress = DAC_A;
      break;
    case 'B':
      dacAddress = DAC_B;
      break;
    default:
      Serial.println("Ошибка: Неверный канал. Используйте A или B.");
      return;
  }

  // Получаем значение
  String valueStr = commandPart.substring(1);
  int value = valueStr.toInt();
  if (value < 0 || value > 4095) {
    Serial.println("Ошибка: Значение должно быть в диапазоне 0-4095.");
    return;
  }

  // Обновляем ЦАП с указанным усилением
  updateDac(dacAddress, value);
  Serial.print("Канал ");
  Serial.print(channelChar);
  Serial.print(" установлен в значение: ");
  Serial.print(value);
  Serial.print("\n");
}



/**
* @brief Выводит приветственное сообщение и справку по командам.
*/
void printWelcomeMessage() {
  Serial.println("\n--- Тестер для ЦАП DAC7612 ---");
  Serial.println("Готов к приему команд.");
  printHelp();
}

/**
* @brief Выводит справку по командам.
*/

void printHelp() {
  Serial.println("\n--- Инструкция ---");
  Serial.println("Формат установки значения: [Канал][Значение] [Усиление]");
  Serial.println(" [Канал]   - A или B");
  Serial.println(" [Значение] - от 0 до 4095");
  Serial.println("Примеры:");
  Serial.println(" A512    - Установить на выходе A значение 512");
  Serial.println(" C1023   - Установить на выходе C значение 1023");
  Serial.println("\nСпециальные команды:");
  Serial.println(" R      - Сбросить все выходы ЦАП");
  Serial.println(" H или ?   - Показать эту справку");
  Serial.println(" T[К]   - Запустить тест. [К] - канал");
  Serial.println(" Примеры теста:");
  Serial.println("  TA     - Запустить тест канала A");
  Serial.println("-------------------------------------------------------------------------");
}