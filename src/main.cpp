#include <Arduino.h>
#include <ArduinoOTA.h>
#include <ESPTelnet.h>
#include <ESPmDNS.h>
#include <TMCStepper.h>
#include <WebServer.h>
#include <WiFi.h>
// #include <Adafruit_NeoPixel.h>

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <WebSocketsServer.h>

#if (defined(CONFIG_IDF_TARGET_ESP32C3) || defined(ARDUINO_ESP32C3_DEV))
// Alternativa: macro que ignora o parâmetro core
#define xTaskCreatePinnedToCore(task, name, stack, param, prio, handle, core)  \
  xTaskCreate(task, name, stack, param, prio, handle)
#endif

#include <Preferences.h>
#include <Wire.h>

#if (defined(CONFIG_IDF_TARGET_ESP32C3) || defined(ARDUINO_ESP32C3_DEV))
// ESP32-ESP32S2-AnalogWrite
//  #include <pwmWrite.h>
// Pwm oServo = Pwm();
#include <ESP32Servo.h>
Servo oServo;

#include <MT6701.h>
#elif (defined(CONFIG_IDF_TARGET_ESP32S3) || defined(ARDUINO_ESP32S3_DEV))
#include <ESP32ServoController.h>
using namespace MDO::ESP32ServoController;
ServoController oServo;

#include "MT6701.hpp"

#elif 0
#include <Servo.h>;
Servo oServo;

#include <MT6701.h>
#endif

Preferences prefs;

ESPTelnet telnet;
MT6701 tonearm;
#define MT6701_ADDR 0x06

#define DEBUG_PRINT(x)                                                         \
  do {                                                                         \
    telnet.println(x);                                                         \
    Serial.println(x);                                                         \
  } while (0)
#define DEBUG_PRINTF(...)                                                      \
  do {                                                                         \
    telnet.printf(__VA_ARGS__);                                                \
    Serial.printf(__VA_ARGS__);                                                \
  } while (0)

// Defina o pino e número de LEDs (geralmente 1 no onboard)
//#define LED_PIN 8 // Tente 48 primeiro (mais comum no N8)
// #define LED_PIN 38    // Se não funcionar com 48, teste 38 (algumas revisões
// v1.1)
//#define NUM_LEDS 1

// Adafruit_NeoPixel pixels(NUM_LEDS, LED_PIN, NEO_GRB + NEO_KHZ800);

bool wifiConectadoAnterior = false;

// Velocidade desejada (RPM) - você pode mudar via Serial
volatile float targetRPM = 33.33; // ← ALTERE AQUI ou via Serial Monitor
float currentRPM = 0.0;
float targetRPMSet = 0.0;
unsigned long lastRampUpdate = 0;
const unsigned long RAMP_INTERVAL_MS = 20; // atualiza a cada 20 ms
float rampIncrementPerStep = 0;            // calculado quando inicia rampa
bool isRamping = false;
float tonearmAngle = 0;
float tonearmAngleMax = 160.0;  // ângulo acima do qual o braço é considerado levantado
float tonearmAngleMin = 125.0;  // ângulo abaixo do qual o final de disco é detectado

static const int servoPin = 10;

static const int tonearmPin_SDA = 6;
static const int tonearmPin_SCL = 7;

bool motorLigado = false;     // Estado inicial
bool posicaoLift = true;      // Estado inicial
float posicaoLiftMin = 120.0; // baixado
float posicaoLiftMax = 80.0;  // levantado
bool finalDisco = false;

unsigned long tempoDescidaLigarMs = 1200;
unsigned long tempoSubidaDesligarMs = 2400;
bool motorShutdownActive = false;
unsigned long motorShutdownTime = 0;
float motorShutdownDelayMs = 3000.0f;

bool manualOperation = false;

// Debounce para ligar motor ao baixar tonearm
unsigned long lowAngleStartTime = 0; // Timestamp quando ângulo primeiro <=160°
unsigned long DEBOUNCE_DELAY_MS = 1500; // 2 segundos
bool debounceLowAngleActive =
    false; // Flag para rastrear se estamos contando tempo

// Leitura e filtragem do ângulo do braço
unsigned long lastAngleRead = 0;
static const unsigned long ANGLE_READ_INTERVAL_MS = 20;
// Filtro exponencial: 0.30 a 50 Hz ≈ 15 ms de constante de tempo — corta o
// ruído de leitura do MT6701 sem atrasar de forma perceptível a detecção.
static const float ANGLE_FILTER_ALPHA = 0.30f;
bool angleFilterReady = false;
// Confirmação antes de desligar por ângulo fora da faixa.
unsigned long outOfRangeStartTime = 0;
static const unsigned long OFF_CONFIRM_MS = 120;

// STEPPER MOTOR

const float CLOCK_CORRECTION =
    1.01099f; // comece com esse valor e ajuste ±0.001 até bater exato
// Motor NEMA17 padrão (200 passos/volta)
#define FULL_STEPS 200
#define MICROSTEPS 256
// Pinos UART no ESP32 (half-duplex)
#define UART_RX_PIN 5
#define UART_TX_PIN 4

// Corrente RMS (ajuste conforme seu motor - comece baixo!)
#define RMS_CURRENT_MA 700 // Ex: 400-800mA para NEMA17 comum

// Pinos UART para o TMC2209
#define DRIVER_ADDRESS 0b00 // Endereço padrão
#define R_SENSE 0.11f       // Valor padrão para drivers StepStick

// Pinos
// const int pinoDirecao = 0;
// const int pinoPasso = 1;
const int pinoEnable = 2;

HardwareSerial mySerial(1);
TMC2209Stepper driver(&mySerial, R_SENSE, DRIVER_ADDRESS);

// Configuração Wifi dinâmico
// (As credenciais serão lidas da memória NVS)

WebServer server(80);
WebSocketsServer webSocket = WebSocketsServer(81);
unsigned long lastStatusUpdate = 0;

// TMC2209
// Variáveis de Controle
float rpmSelecionado = 33.333;
float ajusteFino33 = 1.0;
float ajusteFino45 = 1.0;
float posicaoServo = posicaoLiftMax;
unsigned long motorStartupTime = 0;
bool motorStartupActive = false;

bool atualizando = false;

// ===================== LIFT / SERVO =====================
// Pulse width range for the servo — adjust if your servo has a different range.
// Common micro servos: 500–2500 µs (≈ 0.09° per µs → ~0.1° resolution).
static const int SERVO_MIN_US = 500;
static const int SERVO_MAX_US = 2500;

// LEDC timer width for the servo PWM. ESP32Servo defaults to 10 bits on the C3,
// which at 50 Hz means 20000 µs / 1024 = 19.5 µs per tick — about 1.8° per step.
// The 40° of lift travel would then land on only ~21 distinct positions, which
// is what makes the movement look stepped no matter how smooth the ramp is.
// 14 bits (the C3 maximum) gives 1.22 µs/tick ≈ 0.11° per step.
static const int SERVO_TIMER_BITS = 14;

// Speed/acceleration limits used when the lift is dragged from the web UI.
static const float SERVO_MANUAL_VMAX = 35.0f;  // °/s
static const float SERVO_MANUAL_AMAX = 120.0f; // °/s²

// Servo control task tick. 20 ms is one servo frame at 50 Hz — writing faster
// than the frame rate cannot produce any extra motion.
static const uint32_t SERVO_TICK_MS = 20;

// Keep the servo powered after a move settles. Set to false only if your lift
// holds its position mechanically: cutting the pulses removes the idle buzz
// (which travels into the plinth and the stylus), but on a lift that is not
// self-holding the arm would drop.
static const bool SERVO_HOLD_ALWAYS = false;
static const unsigned long SERVO_RELEASE_DELAY_MS = 600;

// Motion state. currentServoPos/servoVel are owned by servoTask; the target and
// the profile limits are published by moveServo()/trackServo() under servoMux.
static portMUX_TYPE servoMux = portMUX_INITIALIZER_UNLOCKED;
static float currentServoPos = posicaoLiftMax;
static float servoVel = 0.0f; // °/s
static volatile float targetServoPos = posicaoLiftMax;
static volatile float servoVmax = SERVO_MANUAL_VMAX;
static volatile float servoAmax = SERVO_MANUAL_AMAX;
static volatile bool servoHold = true;
static int lastServoWriteUs = -1;

// Writes a fractional degree value using microseconds instead of integer degrees.
// oServo.write(int) truncates to whole degrees; this gives sub-degree resolution.
inline void writeServoAngle(float deg) {
  int us = (int)lroundf(SERVO_MIN_US + (deg / 180.0f) * (SERVO_MAX_US - SERVO_MIN_US));
  us = constrain(us, SERVO_MIN_US, SERVO_MAX_US);
  if (us == lastServoWriteUs)
    return; // LEDC holds the last duty; re-writing the same value does nothing
  lastServoWriteUs = us;
  oServo.writeMicroseconds(us);
}

// Starts a timed move. `time` is the nominal travel time in ms; the profile is
// triangular (accelerate over the first half, decelerate over the second), so
// covering distance D in time T needs vmax = 2D/T and amax = 4D/T².
// Re-targeting mid-move is safe: servoTask carries its current velocity over
// and re-plans instead of restarting the ramp from a standstill.
void moveServo(float angle, unsigned long time, bool hold) {
#if (defined(CONFIG_IDF_TARGET_ESP32C3) || defined(ARDUINO_ESP32C3_DEV))
  float distance = fabsf(angle - currentServoPos);
  float vmax, amax;

  if (time == 0 || distance < 0.01f) {
    // Immediate move: let the follower snap on its next tick.
    vmax = 100000.0f;
    amax = 1000000.0f;
  } else {
    float T = time / 1000.0f;
    vmax = 2.0f * distance / T;
    amax = 4.0f * distance / (T * T);
  }

  portENTER_CRITICAL(&servoMux);
  targetServoPos = angle;
  servoVmax = vmax;
  servoAmax = amax;
  servoHold = hold;
  portEXIT_CRITICAL(&servoMux);
#elif (defined(CONFIG_IDF_TARGET_ESP32S3) || defined(ARDUINO_ESP32S3_DEV))
  oServo.moveTo(angle, time, hold);
#elif 0
  oServo.write(servoPin, angle);
#endif
}

// Continuous target update for the web UI slider. Dragging the slider emits an
// event per pixel; feeding each one to moveServo() would restart a new ramp
// from zero velocity every few milliseconds, which is felt as stutter. Here the
// speed limit stays fixed so the whole drag comes out as one continuous motion.
void trackServo(float angle) {
#if (defined(CONFIG_IDF_TARGET_ESP32C3) || defined(ARDUINO_ESP32C3_DEV))
  portENTER_CRITICAL(&servoMux);
  targetServoPos = angle;
  servoVmax = SERVO_MANUAL_VMAX;
  servoAmax = SERVO_MANUAL_AMAX;
  servoHold = true;
  portEXIT_CRITICAL(&servoMux);
#else
  moveServo(angle, 200, true);
#endif
}

#if (defined(CONFIG_IDF_TARGET_ESP32C3) || defined(ARDUINO_ESP32C3_DEV))
// Runs the lift on its own fixed 20 ms tick. Keeping it out of loop() is what
// makes the motion fluid: loop() also serves HTTP, telnet, OTA and the TMC2209
// UART, and those can stall it for tens of milliseconds at a time.
static void servoTask(void *) {
  const float dt = SERVO_TICK_MS / 1000.0f;
  TickType_t lastWake = xTaskGetTickCount();
  unsigned long settledAt = 0;
  bool servoReleased = false;

  for (;;) {
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(SERVO_TICK_MS));

    float target, vmax, amax;
    bool hold;
    portENTER_CRITICAL(&servoMux);
    target = targetServoPos;
    vmax = servoVmax;
    amax = servoAmax;
    hold = servoHold;
    portEXIT_CRITICAL(&servoMux);

    float distance = target - currentServoPos;

    // Settled: park on the target and optionally cut the pulses.
    if (fabsf(distance) < 0.02f && fabsf(servoVel) < 0.5f) {
      currentServoPos = target;
      servoVel = 0.0f;
      posicaoServo = currentServoPos;

      if (!hold && !SERVO_HOLD_ALWAYS) {
        if (servoReleased)
          continue; // já sem pulso: não reenergiza a cada tick
        if (settledAt == 0)
          settledAt = millis();
        if (millis() - settledAt >= SERVO_RELEASE_DELAY_MS) {
          oServo.release();
          lastServoWriteUs = -1; // força uma escrita real no próximo movimento
          servoReleased = true;
          continue;
        }
      }

      writeServoAngle(currentServoPos);
      continue;
    }
    settledAt = 0;
    servoReleased = false;

    // Fastest speed we can still be at and brake to a stop exactly on target.
    float vStop = sqrtf(2.0f * amax * fabsf(distance));
    float vDesired = copysignf(fminf(vmax, vStop), distance);

    // Acceleration limit — this is what removes the abrupt start and stop.
    float dv = vDesired - servoVel;
    float dvMax = amax * dt;
    servoVel += constrain(dv, -dvMax, dvMax);

    currentServoPos += servoVel * dt;

    // Never step past the target.
    if ((distance > 0 && currentServoPos > target) ||
        (distance < 0 && currentServoPos < target)) {
      currentServoPos = target;
      servoVel = 0.0f;
    }

    posicaoServo = currentServoPos;
    writeServoAngle(currentServoPos);
  }
}
#endif


bool verificarSensorMT6701() {
  // Inicia uma transmissão vazia para o endereço do sensor
  Wire.beginTransmission(MT6701_ADDR);
  
  // endTransmission(true) envia o sinal de STOP e retorna o status da tentativa
  byte erro = Wire.endTransmission(true); 
  
  if (erro == 0) {
    DEBUG_PRINT("[SUCESSO] Sensor MT6701 encontrado e respondendo!");
    return true;
  } else {
    DEBUG_PRINTF("[ERRO] Falha ao conectar com o MT6701. Código do erro Wire: %d\n", erro);
    //DEBUG_PRINTF(erro); // Se der 5 (timeout) ou 2 (NACK), a fiação está ruim
    return false;
  }
}


// Every TMC2209 register read is a blocking UART transaction: TMCStepper does
// delay(2) before scanning for the reply and delay(2) after it, and retries on
// CRC error. The previous version read DRV_STATUS three times per loop() — once
// directly, once inside otpw() and once inside ot() — stalling the loop for
// 12 ms or more on every single iteration, and far longer whenever the UART
// glitched. One read every 2 s, decoded locally, costs the same as one third of
// one of those old iterations.
static unsigned long lastThermalCheck = 0;
static const unsigned long THERMAL_CHECK_INTERVAL_MS = 2000;

void checkThermalStatus() {
  if (millis() - lastThermalCheck < THERMAL_CHECK_INTERVAL_MS)
    return;
  lastThermalCheck = millis();

  TMC2208_n::DRV_STATUS_t status{0};
  status.sr = driver.DRV_STATUS();

  // otpw: Over Temperature Pre-Warning (~120°C)
  if (status.otpw) {
    DEBUG_PRINT("ALERTA: Driver atingiu 120°C! Considere reduzir a corrente.");
  }

  // ot: Over Temperature Critical (~150°C)
  if (status.ot) {
    DEBUG_PRINT("ERRO: Driver desligado por superaquecimento!");
  }
}

// ===================== FUNÇÃO DE RPM =====================
// Calcula VACTUAL corretamente (fCLK = 12 MHz interno)
void setRPM(float rpm) {
  if (rpm == 0) {
    driver.VACTUAL(0);
    digitalWrite(pinoEnable, HIGH);
    return;
  } else {
    digitalWrite(pinoEnable, LOW);
  }
  // rpm = rpm * 0.99;

  // Velocidade em microsteps/segundo
  float usteps_per_sec = (rpm / 60.0f) * FULL_STEPS * MICROSTEPS;

  // Fórmula oficial do datasheet TMC2209
  // VACTUAL = usteps/s * (2^24 / 12.000.000)
  // int32_t vactual = (int32_t)round(usteps_per_sec * (16777216.0f /
  // 12000000.0f));
  float factor = 16777216.0f / (12000000.0f * CLOCK_CORRECTION);
  int32_t vactual = (int32_t)round(usteps_per_sec * factor);

  driver.VACTUAL(vactual);
  DEBUG_PRINTF("VACTUAL = %ld  (RPM = %.1f)\n", vactual, rpm);
}

// Acelera gradualmente até a RPM alvo
// accelTimeMs = tempo total da rampa em milissegundos (ex: 2000 = 2 segundos)
// currentRPM = velocidade atual (guarde em uma variável global)
void accelerateTo(float targetRPM, unsigned long accelTimeMs = 1500) {
  if (targetRPM <= 0) {
    driver.VACTUAL(0);
    currentRPM = 0;
    return;
  }

  float startRPM = currentRPM; // começa de onde está
  if (startRPM < 0)
    startRPM = 0;

  unsigned long startTime = millis();
  unsigned long elapsed;

  do {
    elapsed = millis() - startTime;
    float progress = (float)elapsed / accelTimeMs;
    if (progress > 1.0)
      progress = 1.0;

    float nowRPM = startRPM + (targetRPM - startRPM) * progress;
    setRPM(nowRPM); // usa a função setRPM que já existe

    delay(10); // atualização a cada ~10 ms → suave o suficiente
  } while (elapsed < accelTimeMs);

  currentRPM = targetRPM; // atualiza a variável global
  setRPM(targetRPM);      // garante o valor final exato
}

void toggleMotor(bool ligar = false) {
  // O movimento do lift é comandado primeiro: quanto antes o servoTask receber
  // o alvo, antes a rampa começa. As transações UART do driver abaixo levam
  // alguns ms cada e não devem ficar na frente do braço.
  if (ligar) {
    // Cancela shutdown pendente se estiver ligando
    motorShutdownActive = false;

    moveServo(posicaoLiftMin, tempoDescidaLigarMs, true);
    posicaoLift = false;

    int8_t result = driver.test_connection();
    if (result == 0) {
      DEBUG_PRINT("SUCESSO: UART comunicando!");
    } else {
      DEBUG_PRINTF("ERRO: Falha na comunicação (Código: %d)\n", result);
      DEBUG_PRINT("Verifique: 1. Alimentação VMOT (12V) ligada? 2. Resistor de "
                  "1k? 3. Pinos TX/RX invertidos?");
      digitalWrite(pinoEnable, HIGH);
    }

    // liga motor
    driver.rms_current(1000); // 1000mA (limite do motor)
    setRPM(targetRPM);

    // Inicia timer não bloqueante para voltar a corrente normal
    motorStartupTime = millis();
    motorStartupActive = true;

  } else {
    // Cancela startup pendente se estiver desligando
    motorStartupActive = false;

    moveServo(posicaoLiftMax, tempoSubidaDesligarMs, false);
    posicaoLift = true;

    // Inicia timer NÃO-BLOQUEANTE para desligar o motor após o servo subir.
    // O atraso acompanha o tempo de subida configurado: com um valor fixo de
    // 3 s, qualquer tempoSubida acima disso pararia o prato com a agulha ainda
    // apoiada no disco.
    motorShutdownActive = true;
    motorShutdownTime = millis();
    motorShutdownDelayMs = tempoSubidaDesligarMs + 400.0f;
  }
  motorLigado = ligar;
}

void startRampTo(float newTargetRPM, float accelTimeSeconds = 2.0) {
  targetRPMSet = newTargetRPM;

  if (accelTimeSeconds <= 0.05)
    accelTimeSeconds = 0.05;

  float deltaRPM = newTargetRPM - currentRPM;
  float steps = (accelTimeSeconds * 1000.0) / RAMP_INTERVAL_MS;

  rampIncrementPerStep = deltaRPM / steps;

  isRamping = true;
  lastRampUpdate = millis();
}

File fsUploadFile;
void handleFileUpload() {
  HTTPUpload &upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    String filename = upload.filename;
    if (!filename.startsWith("/"))
      filename = "/" + filename;
    fsUploadFile = LittleFS.open(filename, "w");
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (fsUploadFile) {
      fsUploadFile.write(upload.buf, upload.currentSize);
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    if (fsUploadFile) {
      fsUploadFile.close();
    }
  }
}

void handleFileList() {
  String json = "[";
  fs::File root = LittleFS.open("/");
  if (root && root.isDirectory()) {
    File file = root.openNextFile();
    bool first = true;
    while (file) {
      if (!first)
        json += ",";
      json += "{\"name\":\"";
      json += String(file.name());
      json += "\",\"size\":";
      json += String(file.size());
      json += "}";
      file = root.openNextFile();
      first = false;
    }
  }
  json += "]";
  server.send(200, "application/json", json);
}

void broadcastStatus() {
  JsonDocument doc;
  doc["motorLigado"] = motorLigado;

//#if (defined(CONFIG_IDF_TARGET_ESP32C3) || defined(ARDUINO_ESP32C3_DEV))
  doc["tonearmAngle"] = tonearmAngle;
//#elif (defined(CONFIG_IDF_TARGET_ESP32S3) || defined(ARDUINO_ESP32S3_DEV))
//  doc["tonearmAngle"] = tonearm.getAngleDegrees();
//#elif 0
//  doc["tonearmAngle"] = tonearm.angleRead();
//#endif

  doc["manualOp"] = manualOperation;

  doc["rpm"] = rpmSelecionado;
  doc["servoPos"] = posicaoServo;
  doc["liftMax"] = posicaoLiftMax;
  doc["liftMin"] = posicaoLiftMin;

  String jsonStr;
  serializeJson(doc, jsonStr);
  webSocket.broadcastTXT(jsonStr);
}

void webSocketEvent(uint8_t num, WStype_t type, uint8_t *payload,
                    size_t length) {
  if (type == WStype_TEXT) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, payload);
    if (!error) {
      String cmd = doc["cmd"].as<String>();
      if (cmd == "toggle") {
        toggleMotor(!motorLigado);
      } else if (cmd == "rpm") {
        float r = doc["val"].as<float>();
        if (r < 40)
          rpmSelecionado = 33.333;
        else
          rpmSelecionado = 45.0;
        targetRPM = rpmSelecionado;
        // Só aplica se o prato já estiver girando. setRPM() faz
        // digitalWrite(pinoEnable, LOW), então trocar 33/45 com o motor
        // desligado fazia o prato sair girando sozinho com o braço no ar.
        if (motorLigado)
          setRPM(targetRPM);
      } else if (cmd == "servo") {
        float novaPos = doc["val"].as<float>();
        if (novaPos >= posicaoLiftMax && novaPos <= posicaoLiftMin) {
          trackServo(novaPos);
        }
      } else if (cmd == "oper") {
        if (doc["val"] == "manual") {
          manualOperation = true;
        } else if (doc["val"] == "auto") {
          manualOperation = false;
        }
        prefs.begin("config", false);
        prefs.putBool("manualOp", manualOperation);
        prefs.end();
      }
    }
  }
}

void setup() {
  Serial.begin(115200); // use Serial normal do ESP32 para debug
  Serial.setTxTimeoutMs(
      0); // Evita que o ESP32 trave se o Serial Monitor estiver fechado
  DEBUG_PRINT("Setup init...");

#if (defined(CONFIG_IDF_TARGET_ESP32C3) || defined(ARDUINO_ESP32C3_DEV))
  // Runtime logic for C3 — o attach e a primeira posição ficam no fim do
  // setup(), depois de carregar posicaoLiftMax da NVS.
#elif (defined(CONFIG_IDF_TARGET_ESP32S3) || defined(ARDUINO_ESP32S3_DEV)) && 0
  // Runtime logic for S3
  // configure our main settings in the ESP32 LEDC registry
  Esp32LedcRegistry::instance()->begin(
      LEDC_CONFIG_ESP32_S3); // change this for the relevant
  BestAvailableFactory
      oTimerChannelFactory; // used to select the best available timer & channel
                            // based on the hardware setup
  ServoFactoryDecorator oFactoryDecorator(
      oTimerChannelFactory); // let this ServoFactoryDecorator define the servo
                             // frequency to use and such
  // the above two are needed (variable scope related, in 'begin' only)

  // if (!oServo.begin(oFactoryDecorator, servoPin)) {
  // //3rd parameter is the default angle to start from: 90 degrees in this case
  // Serial.println("  failed to init the servo..");
  // pixels.setPixelColor(0, pixels.Color(255, 255, 0));
  // pixels.show();
  // return;
  //}
#elif 0
  // Handle other models
  oServo.attach(servoPin);
#endif

  DEBUG_PRINT("Servo...OK");

  // pinMode(pinoDirecao, OUTPUT);
  // pinMode(pinoPasso, OUTPUT);
  pinMode(pinoEnable, OUTPUT);

  // digitalWrite(pinoDirecao, LOW);
  digitalWrite(pinoEnable, HIGH); // deixar desligado
  // digitalWrite(pinoPasso, LOW);

  DEBUG_PRINT("Pins...OK");


  // pixels.begin();           // Inicializa o NeoPixel
  // pixels.setBrightness(50); // 0-255, comece baixo para não ofuscar (50 é
  // bom) pixels.clear();           // Apaga o LED no início
  // pixels.setPixelColor(0, pixels.Color(0, 0, 255));  // Blue
  // pixels.show();

  // Inicia comunicação UART com o Driver
  mySerial.begin(115200, SERIAL_8N1, UART_RX_PIN, UART_TX_PIN);

  driver.begin();
  delay(200);
  driver.toff(2); // Habilita o driver
  driver.rms_current(RMS_CURRENT_MA);
  // driver.mstep_reg_select(1);  // necessary for TMC2208 to set microstep
  // register with UART
  driver.microsteps(MICROSTEPS);
  driver.I_scale_analog(false); // Usa corrente via UART (não potenciômetro)

  driver.en_spreadCycle(
      false);                  // DESLIGA SpreadCycle (obrigatório para Stealth)
  driver.pwm_autoscale(false); // Ativa StealthChop2
  driver.pwm_freq(2);          // Auto-tuning do PWM (ainda mais silencioso)
  driver.pwm_ofs(150); // Valor de amplitude inicial (ajusta a força do campo
                       // magnético parado)
  driver.pwm_grad(4);  // Gradiente de aceleração do PWM
  driver.pwm_autograd(true); // Auto-tuning do PWM (ainda mais silencioso)

  driver.TPWMTHRS(0); // Fica 100% em StealthChop (sem troca de modo)

  DEBUG_PRINT("Driver...OK");
  // Ajustes finos para ruído em repouso
  // driver.iholddelay(10);          // Atraso para reduzir corrente em repouso
  // driver.TPOWERDOWN(128);         // Tempo para entrar em modo de economia
  // driver.pwm_temp_stepdown(true); // Proteção térmica que reduz ruído

  int8_t result = driver.test_connection();

  if (result == 0) {
    DEBUG_PRINT("SUCESSO: UART comunicando!");
    Serial.print("SUCESSO: UART comunicando!");
  } else {
    DEBUG_PRINTF("ERRO: Falha na comunicação (Código: %d)\n", result);
    Serial.printf("ERRO: Falha na comunicação (Código: %d)\n", result);
    DEBUG_PRINT("Verifique: 1. Alimentação VMOT (12V) ligada? 2. Resistor de "
                "1k? 3. Pinos TX/RX invertidos?");
    digitalWrite(pinoEnable, HIGH);
  }
  // pixels.setPixelColor(0, pixels.Color(255, 0, 255));  // Purple
  // pixels.show();

  // Inicializar LittleFS primeiro para poder servir a página AP
  if (!LittleFS.begin(true)) {
    Serial.println("LittleFS Mount Failed");
    DEBUG_PRINT("LitleFS...Mount Failed");
  } else {
    DEBUG_PRINT("LitleFS...OK");
  }

  // Obter credenciais salvas
  prefs.begin("config", false);
  String savedSSID = prefs.getString("wifi_ssid", "");
  String savedPass = prefs.getString("wifi_pass", "");
  prefs.end();

  bool isAPMode = false;

  if (savedSSID != "") {
    WiFi.mode(WIFI_STA);
    WiFi.begin(savedSSID.c_str(), savedPass.c_str());
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) { // Aguarda 10s
      delay(500);
      attempts++;
    }
  }

  if (WiFi.status() != WL_CONNECTED) {
    // Falhou ou não havia SSID. Inicia Access Point
    // WIFI_AP_STA mantém a interface STA ativa para permitir scan de redes
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP("GIRA_Setup");
    isAPMode = true;
    DEBUG_PRINT("Wifi falhou/ausente. Modo AP iniciado: GIRA_Setup");
    DEBUG_PRINT(WiFi.softAPIP().toString().c_str());
  } else {
    DEBUG_PRINT("Wifi...OK");
    DEBUG_PRINT(WiFi.localIP().toString().c_str());

    // Configuração OTA, Telnet e mDNS só em modo STA
    ArduinoOTA.setHostname("gira");
    telnet.begin(); // Inicia servidor Telnet na porta 23 padrão
    telnet.println("Use como Serial Monitor remoto.");
    DEBUG_PRINT("Telnet...OK");
    MDNS.begin("gira");
  }

  // Rotas do Servidor
  server.on("/", HTTP_GET, [isAPMode]() {
    DEBUG_PRINT("On / handler...");
    if (isAPMode) {
      server.sendHeader("Location", "/wifi.html", true);
      server.send(302, "text/plain", "");
      return;
    }
    File file = LittleFS.open("/index.html", "r");
    if (!file) {
      DEBUG_PRINT("404 error...");
      server.send(404, "text/plain",
                  "Erro 404: Arquivo index.html não encontrado! Você esqueceu "
                  "de fazer o Upload Filesystem Image?");
      return;
    }
    server.streamFile(file, "text/html");
    file.close();
  });

  server.on("/get_config", HTTP_GET, []() {
    String json = "{";
    json += "\"liftMax\":" + String(posicaoLiftMax, 1) + ",";
    json += "\"liftMin\":" + String(posicaoLiftMin, 1) + ",";
    json += "\"tonearmMax\":" + String(tonearmAngleMax, 1) + ",";
    json += "\"tonearmMin\":" + String(tonearmAngleMin, 1) + ",";
    json += "\"debounceSec\":" + String(DEBOUNCE_DELAY_MS / 1000.0, 2) + ",";
    json += "\"tempoDescida\":" + String(tempoDescidaLigarMs) + ",";
    json += "\"tempoSubida\":" + String(tempoSubidaDesligarMs);
    json += "}";
    server.send(200, "application/json", json);
  });

  server.on("/salvar", []() {
    if (server.hasArg("liftMax") && server.hasArg("liftMin") &&
        server.hasArg("tonearmMax") && server.hasArg("tonearmMin") &&
        server.hasArg("debounce") && server.hasArg("tempoDescida") && server.hasArg("tempoSubida")) {
      float newMax = server.arg("liftMax").toFloat();
      float newMin = server.arg("liftMin").toFloat();
      float newTonearmMax = server.arg("tonearmMax").toFloat();
      float newTonearmMin = server.arg("tonearmMin").toFloat();
      float newDebounceSec = server.arg("debounce").toFloat();
      unsigned long newTempoDescida = server.arg("tempoDescida").toInt();
      unsigned long newTempoSubida = server.arg("tempoSubida").toInt();
      if (newMax >= 0 && newMax <= 180 && newMin >= 0 && newMin <= 180 &&
          newMax < newMin && newTonearmMin >= 0 && newTonearmMin <= 180 &&
          newTonearmMax >= 0 && newTonearmMax <= 180 && newTonearmMin < newTonearmMax &&
          newDebounceSec >= 0.5 && newDebounceSec <= 10.0 &&
          newTempoDescida >= 0 && newTempoSubida >= 0) {
        prefs.begin("config", false);
        prefs.putFloat("liftMax", newMax);
        prefs.putFloat("liftMin", newMin);
        prefs.putFloat("tonearmAngleMax", newTonearmMax);
        prefs.putFloat("tonearmAngleMin", newTonearmMin);
        prefs.putULong("debounceMs", (unsigned long)(newDebounceSec * 1000));
        prefs.putULong("tempoDescida", newTempoDescida);
        prefs.putULong("tempoSubida", newTempoSubida);
        prefs.end();
        posicaoLiftMax = newMax;
        posicaoLiftMin = newMin;
        tonearmAngleMax = newTonearmMax;
        tonearmAngleMin = newTonearmMin;
        DEBOUNCE_DELAY_MS = (unsigned long)(newDebounceSec * 1000);
        tempoDescidaLigarMs = newTempoDescida;
        tempoSubidaDesligarMs = newTempoSubida;
        telnet.printf(
            "Config salva: liftMax=%.1f, liftMin=%.1f, tonearmMax=%.1f, tonearmMin=%.1f, debounce=%lu ms, descida=%lu ms, subida=%lu ms\n",
            posicaoLiftMax, posicaoLiftMin, tonearmAngleMax, tonearmAngleMin, DEBOUNCE_DELAY_MS, tempoDescidaLigarMs, tempoSubidaDesligarMs);
        server.send(200, "text/plain", "Configurações salvas com sucesso!");
      } else {
        server.send(400, "text/plain",
                    "Valores inválidos. Verifique os limites.");
      }
    } else {
      server.send(400, "text/plain", "Parâmetros ausentes.");
    }
  });

  server.on("/save_wifi", []() {
    if (server.hasArg("ssid") && server.hasArg("pass")) {
      String newSSID = server.arg("ssid");
      String newPass = server.arg("pass");
      prefs.begin("config", false);
      prefs.putString("wifi_ssid", newSSID);
      prefs.putString("wifi_pass", newPass);
      prefs.end();

      server.send(200, "text/plain", "OK");
      delay(500);
      ESP.restart();
    } else {
      server.send(400, "text/plain", "Parâmetros ausentes");
    }
  });

  server.on("/wifi.html", HTTP_GET, []() {
    File file = LittleFS.open("/wifi.html", "r");
    if (!file) {
      server.send(404, "text/plain",
                  "wifi.html não encontrado. Faça upload do Filesystem Image!");
      return;
    }
    server.streamFile(file, "text/html");
    file.close();
  });

  server.on("/scan_wifi", HTTP_GET, []() {
    int n = WiFi.scanNetworks();
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    for (int i = 0; i < n; i++) {
      JsonObject net = arr.add<JsonObject>();
      net["ssid"] = WiFi.SSID(i);
      net["rssi"] = WiFi.RSSI(i);
      net["enc"]  = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN) ? 1 : 0;
    }
    WiFi.scanDelete();
    String json;
    serializeJson(doc, json);
    server.send(200, "application/json", json);
  });

  DEBUG_PRINT("Server routes...OK");

  server.serveStatic("/", LittleFS, "/");
  server.on("/upload", HTTP_POST, []() { server.send(200); }, handleFileUpload);
  server.on("/list", HTTP_GET, handleFileList);

  webSocket.begin();
  webSocket.onEvent(webSocketEvent);

  DEBUG_PRINT("Websocket...OK");

  ArduinoOTA.onStart([]() {
    atualizando = true;
    digitalWrite(pinoEnable, HIGH);
  });
  ArduinoOTA.begin();
  server.begin();

  DEBUG_PRINT("OTA...OK");

  // Carregar configurações salvas da NVS
  prefs.begin("config", false); // namespace "config"

  posicaoLiftMax =
      prefs.getFloat("liftMax", 80.0f); // default 80.0 se não existir
  posicaoLiftMin = prefs.getFloat("liftMin", 120.0f);       // default 120.0
  tonearmAngleMax = prefs.getFloat("tonearmAngleMax", 160.0f); // default 160.0
  tonearmAngleMin = prefs.getFloat("tonearmAngleMin", 125.0f); // default 125.0
  DEBOUNCE_DELAY_MS = prefs.getULong("debounceMs", 2000UL); // default 2000 ms
  manualOperation = prefs.getBool("manualOp", false);       // default false
  tempoDescidaLigarMs = prefs.getULong("tempoDescida", 1200UL);
  tempoSubidaDesligarMs = prefs.getULong("tempoSubida", 2400UL);

  prefs.end();

  DEBUG_PRINT("Config load...OK");

  telnet.printf(
      "Config carregada: liftMax=%.1f°, liftMin=%.1f°, tonearmMax=%.1f°, tonearmMin=%.1f°, debounce=%lu ms, descida=%lu ms, subida=%lu ms\n",
      posicaoLiftMax, posicaoLiftMin, tonearmAngleMax, tonearmAngleMin, DEBOUNCE_DELAY_MS, tempoDescidaLigarMs, tempoSubidaDesligarMs);

  // Atualiza posicaoServo inicial com o valor salvo
  posicaoServo = posicaoLiftMax;
  currentServoPos = posicaoLiftMax;
  targetServoPos = posicaoLiftMax;
  servoVel = 0.0f;

#if (defined(CONFIG_IDF_TARGET_ESP32C3) || defined(ARDUINO_ESP32C3_DEV))
  // O attach com a faixa explícita faz o mapeamento de writeServoAngle() bater
  // com o que a biblioteca aceita: o default é 544–2400 µs, então os 500–2500
  // usados no cálculo eram silenciosamente cortados nas pontas.
  oServo.attach(servoPin, SERVO_MIN_US, SERVO_MAX_US);
  // Precisa vir DEPOIS do attach: attach() reseta timer_width para o default da
  // biblioteca (10 bits no C3) sempre que o pino ainda não estava conectado.
  oServo.setTimerWidth(SERVO_TIMER_BITS);
  // setTimerWidth() reescala o contador interno, então a primeira posição real
  // tem que ser escrita logo em seguida.
  lastServoWriteUs = -1;
  writeServoAngle(currentServoPos);

  xTaskCreate(servoTask, "servo", 3072, nullptr, 3, nullptr);
  DEBUG_PRINT("Servo task...OK");
#endif
  // Serial.println("Início setup - antes de Wire");



Wire.begin(tonearmPin_SDA,tonearmPin_SCL); // SDA, SCL

#if (defined(CONFIG_IDF_TARGET_ESP32C3) || defined(ARDUINO_ESP32C3_DEV))
  tonearm.initializeI2C(&Wire);
#elif (defined(CONFIG_IDF_TARGET_ESP32S3) || defined(ARDUINO_ESP32S3_DEV))
  tonearm.begin();
#elif 0
  tonearm.begin();
#endif

  DEBUG_PRINT("Tonearm...OK");
  // Serial.println("tonearm.begin OK");
  // setRPM(targetRPM);
  // accelerateTo(targetRPM,3000);
  // startRampTo(targetRPM,3);
}

void loop() {
  webSocket.loop();

  if (motorStartupActive && (millis() - motorStartupTime >= 2000)) {
    driver.rms_current(RMS_CURRENT_MA); // Volta para corrente de cruzeiro
    motorStartupActive = false;
  }

  // Desliga o motor após o tempo de subida do servo (não-bloqueante)
  if (motorShutdownActive && (millis() - motorShutdownTime >= motorShutdownDelayMs)) {
    setRPM(0);
    motorShutdownActive = false;
  }

  // O lift agora roda em servoTask(), num tick fixo de 20 ms, independente da
  // latência variável deste loop.

  if (millis() - lastStatusUpdate > 200) {
    lastStatusUpdate = millis();
    broadcastStatus();
  }

  ArduinoOTA.handle();
  server.handleClient();
  telnet.loop(); // Mantém o Telnet vivo
                 /*
                   bool wifiConectadoAgora = (WiFi.status() == WL_CONNECTED);
               
                   if (wifiConectadoAgora && !wifiConectadoAnterior) {
                     // WiFi acabou de conectar → acende o LED (ex: verde)
                     //pixels.setPixelColor(0, pixels.Color(0, 255, 0));  // Verde (R,G,B)
                     //pixels.show();
                     //Serial.println("WiFi conectado! LED verde aceso.");
                   }
                   else if (!wifiConectadoAgora && wifiConectadoAnterior) {
                     // WiFi desconectou → apaga ou muda cor (ex: vermelho)
                     //pixels.setPixelColor(0, pixels.Color(255, 0, 0));  // Vermelho
                     //pixels.show();
                     //Serial.println("WiFi desconectado! LED vermelho.");
                   }
                   else if (!wifiConectadoAgora) {
                     // Sem conexão → talvez pisque devagar ou apague
                     // pixels.clear();
                     // pixels.show();
                   }
               
                   wifiConectadoAnterior = wifiConectadoAgora;
                 */

  //  acionar o motor conforme o angulo do braço.
  // A leitura I2C é limitada a 20 ms e passa por um filtro exponencial: sem
  // ele, um único valor ruidoso do MT6701 acima de tonearmAngleMax já disparava
  // o desligamento e levantava o braço do nada.
  if (millis() - lastAngleRead >= ANGLE_READ_INTERVAL_MS) {
    lastAngleRead = millis();

    float leitura;
#if (defined(CONFIG_IDF_TARGET_ESP32C3) || defined(ARDUINO_ESP32C3_DEV))
    leitura = tonearm.angleRead();
#elif (defined(CONFIG_IDF_TARGET_ESP32S3) || defined(ARDUINO_ESP32S3_DEV))
    leitura = tonearm.getAngleDegrees();
#else
    leitura = tonearm.angleRead();
#endif

    if (!angleFilterReady) {
      tonearmAngle = leitura;
      angleFilterReady = true;
    } else {
      tonearmAngle += ANGLE_FILTER_ALPHA * (leitura - tonearmAngle);
    }
  }

  //DEBUG_PRINTF("angulo tonearm: %.1f\n", tonearmAngle); // Mantenha para
  // debug

  if (!manualOperation) {
    // Sempre resetar finalDisco quando o braço for levantado (> tonearmAngleMax)
    // Isso permite religar depois de um "fim de disco" se o usuário levantar e
    // abaixar novamente
    if (tonearmAngle > tonearmAngleMax) {
      if (finalDisco) {
        DEBUG_PRINT(
            "Braço levantado → resetando finalDisco para permitir novo play");
        finalDisco = false;
      }
    }
    // Lógica de DESLIGAR. Continua rápida (segurança primeiro), mas exige que a
    // condição se mantenha por OFF_CONFIRM_MS para não reagir a um único pico
    // de ruído do sensor — que aparecia como o braço levantando sozinho.
    if (motorLigado &&
        (tonearmAngle > tonearmAngleMax || tonearmAngle < tonearmAngleMin)) {
      if (outOfRangeStartTime == 0)
        outOfRangeStartTime = millis();

      if (millis() - outOfRangeStartTime >= OFF_CONFIRM_MS) {
        DEBUG_PRINT("angulo DESLIGANDO");
        toggleMotor(false);

        if (tonearmAngle < tonearmAngleMin) {
          DEBUG_PRINT("FINAL DISCO");
          finalDisco = true;
        }

        // Reset debounce ao levantar
        outOfRangeStartTime = 0;
        lowAngleStartTime = 0;
        debounceLowAngleActive = false;
      }
    } else if (motorLigado) {
      outOfRangeStartTime = 0; // voltou para a faixa antes de confirmar
    }

    // Lógica de LIGAR com debounce de 2s (só se ângulo <= tonearmAngleMax e >= tonearmAngleMin por
    // tempo contínuo)
    else if (!motorLigado && !finalDisco) {
      if (tonearmAngle <= tonearmAngleMax && tonearmAngle >= tonearmAngleMin) {
        if (!debounceLowAngleActive) {
          // Começa a contar agora
          lowAngleStartTime = millis();
          debounceLowAngleActive = true;
          DEBUG_PRINT("Iniciando debounce: tonearm baixado detectado");
        }

        // Verifica se já passou 2s contínuos
        if (millis() - lowAngleStartTime >= DEBOUNCE_DELAY_MS) {
          DEBUG_PRINT("Debounce OK - LIGANDO motor após 2s");
          toggleMotor(true);

          // Reset debounce após ligar
          lowAngleStartTime = 0;
          debounceLowAngleActive = false;
        }
      } else {
        // Saiu da faixa → cancela debounce
        lowAngleStartTime = 0;
        debounceLowAngleActive = false;
      }
    }
  }

  checkThermalStatus();

  //if (verificarSensorMT6701()) {
    // Código para continuar o funcionamento normal aqui...
  //} else {
  //  DEBUG_PRINT("Verifique os fios físicos do tonearm antes de prosseguir.");
  //}

  // driver.microsteps(32);
  // uint16_t msread=driver.microsteps();
  // DEBUG_PRINT(" read:ms=");
  // DEBUG_PRINT(msread);
}
