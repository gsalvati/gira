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
// 50 ms entre passos: cada passo é uma escrita UART no VACTUAL, e o write() do
// TMCStepper carrega um delay(2) interno. A 20 ms eram 60 escritas por partida
// só de rampa, o que sozinho engasgava o loop.
const unsigned long RAMP_INTERVAL_MS = 50;
bool isRamping = false;
// A rampa é função do TEMPO DECORRIDO, não da contagem de iterações. A versão
// anterior somava um incremento fixo por volta do loop (lastRampUpdate +=
// RAMP_INTERVAL_MS), então com o loop abaixo de 50 Hz ela esticava na mesma
// proporção — o prato ficava girando devagar por vários segundos.
unsigned long rampStartMs = 0;
unsigned long rampDurationMs = 0;
float rampStartRPM = 0;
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

// O timeout padrão do Wire no ESP32 é 50 ms. Uma leitura sadia do MT6701 a
// 100 kHz leva menos de 1 ms, então 50 ms é 50x mais do que o necessário — e é
// exatamente o que o loop paga, por transação, quando o barramento trava.
static const uint16_t I2C_TIMEOUT_MS = 10;
// Com o sensor mudo não adianta martelar o barramento 50 vezes por segundo:
// cada tentativa travada rouba tempo do servidor web. Depois de algumas falhas
// seguidas as tentativas são espaçadas; volta ao normal na primeira leitura boa.
// Backoff escalonado. Medido no aparelho: com o barramento travado (erro 5 =
// timeout) CADA transação custa ~1000 ms, e o setTimeOut do Wire não vale nesse
// caminho. A 500 ms de intervalo isso consumia dois terços do loop — era a
// causa real da interface lenta e do motor em trancos. Com um sensor morto a
// tentativa passa a ser rara o bastante para não atrapalhar nada.
static const uint8_t SENSOR_FAIL_BACKOFF_AFTER = 5;   // -> 500 ms
static const uint8_t SENSOR_FAIL_GIVEUP_AFTER = 20;   // -> 30 s
static const unsigned long ANGLE_RETRY_INTERVAL_MS = 500;
static const unsigned long ANGLE_GIVEUP_INTERVAL_MS = 30000;
// Tentativa de destravar o barramento. Espaçada em 60 s e só quando o SDA está
// realmente preso em nível baixo: a recuperação derruba e reinstala o driver
// I2C, e fazer isso a cada 5 s indefinidamente é troca de heap à toa quando o
// sensor está apenas ausente (nesse caso o NACK é limpo, o barramento não trava
// e não há nada a recuperar).
static const unsigned long I2C_RECOVER_INTERVAL_MS = 60000;
unsigned long lastI2CRecover = 0;

// Instrumentação do loop. "Às vezes fica lenta" só vira diagnóstico quando dá
// para medir: guarda o pior tempo de uma volta e a taxa de iterações.
unsigned long loopLastStart = 0;
unsigned long loopWindowStart = 0;
uint32_t loopMaxUs = 0;         // pior caso acumulando na janela atual
uint32_t loopMaxUsReported = 0; // pior caso da última janela fechada
uint32_t loopCount = 0;
uint32_t loopHz = 0;

// Cronômetro por fase do loop. Saber que "o loop está lento" não diz nada; o
// que resolve é saber QUAL chamada está segurando. Cada fase guarda o próprio
// pior caso na janela de 1 s.
struct PhaseTimer {
  uint32_t maxUs = 0;      // acumulando na janela atual
  uint32_t reported = 0;   // janela fechada, é o que o /diag mostra
};
PhaseTimer phWs, phHttp, phTelnet, phOta, phBroadcast, phThermal, phSensor,
    phMotor;

#define TIME_PHASE(p, code)                                                    \
  do {                                                                         \
    uint32_t _t0 = micros();                                                   \
    code;                                                                      \
    uint32_t _d = (uint32_t)(micros() - _t0);                                  \
    if (_d > (p).maxUs)                                                        \
      (p).maxUs = _d;                                                          \
  } while (0)

static void rollPhase(PhaseTimer &p) {
  p.reported = p.maxUs;
  p.maxUs = 0;
}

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

// Afinação do StealthChop2. Deixe em false até ter tempo de experimentar.
//
// Ligar isto NÃO é só "mais silencioso": muda o regime de torque do motor por
// completo. Com pwm_autoscale(false) — o original — o rms_current não tem
// efeito nenhum e o motor recebe o que o pwm_ofs=150 mandar, que nesta montagem
// era bem mais do que os 700 mA nominais. Ao ligar a regulação de verdade a
// corrente virou 700 mA de fato, o torque caiu, e o prato de 740 g em
// acionamento direto passou a patinar e andar em trancos.
//
// Para retomar o trabalho de ruído: ligue esta flag e use os comandos "p" e "i"
// do telnet para achar a corrente que mantém a rotação firme, subindo a partir
// de ~900 mA em vez de descer de 700.
static const bool STEALTHCHOP2_TUNING = false;

// Corrente de operação, ajustável em tempo real pelo telnet (comando "i") e
// salva na NVS. A amplitude do cogging e do ripple de torque é proporcional à
// corrente de fase, então baixar isso até o mínimo que ainda segura a rotação
// sob o atrito da agulha é a redução de ruído mais direta que existe aqui.
uint16_t runCurrentMa = RMS_CURRENT_MA;

// Corrente de PARTIDA. O prato é acrílico de 740 g apoiado direto no eixo do
// motor: para um disco de ~30 cm isso dá J = ½mr² ≈ 8e-3 kg·m², que é bastante
// inércia para vencer parado. Eu tinha removido o pico de corrente original de
// 1000 mA achando que a rampa bastaria — não basta, e o motor ficava travado
// sem sair do lugar. O pico volta, agora mantido até o prato estar na rotação.
uint16_t startCurrentMa = 1000;

// Partida do motor. O StealthChop2 tem dois passos de auto-calibração:
//  AT#1: bobinas energizadas e motor PARADO, na corrente vigente, por >130 ms
//        → calibra PWM_OFS_AUTO.
//  AT#2: motor girando → calibra PWM_GRAD_AUTO.
// O código antigo pulava os dois: energizava e mandava VACTUAL cheio no mesmo
// instante, e trocava a corrente no meio da reprodução (o que joga fora a
// calibração). Aqui a calibração é feita já na corrente de partida, e a queda
// para a corrente de cruzeiro acontece só depois do prato estabilizado, em
// degraus pequenos para não dar solavanco nem estalo audível.
enum MotorSpinup {
  SPINUP_IDLE,
  SPINUP_STANDSTILL, // AT#1, parado e energizado
  SPINUP_RAMP,       // acelerando, SpreadCycle, corrente de partida
  SPINUP_SETTLE,     // na rotação, esperando estabilizar
  SPINUP_TAPER       // baixando a corrente até a de cruzeiro
};
MotorSpinup spinupState = SPINUP_IDLE;
unsigned long spinupTime = 0;
uint16_t taperCurrentMa = 0;
static const unsigned long STEALTH_STANDSTILL_MS = 200;
// Rampa generosa: quanto mais longa, menos torque a inércia exige (T = J·α).
// Não briga mais com o tempo de descida do braço porque a agulha agora só desce
// depois que o prato chega na rotação — antes o disco começava com a altura
// subindo junto com a velocidade.
static const float SPINUP_RAMP_S = 1.2f;
// SpreadCycle na partida: torque cheio para arrancar. Se ficar rude demais na
// sua montagem, ponha false e compense subindo a corrente de partida.
static const bool SPINUP_USE_SPREADCYCLE = true;
// Se a máquina de partida travar por qualquer motivo, o braço desce assim mesmo.
static const unsigned long LIFT_DESCENT_FALLBACK_MS = 5000;
bool liftDescentPending = false;
unsigned long motorOnTime = 0;
static const unsigned long SPINUP_SETTLE_MS = 400;
static const unsigned long TAPER_STEP_MS = 60;
static const uint16_t TAPER_STEP_MA = 25;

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

// Manter o servo energizado depois que o movimento assenta, por posição.
// Na posição LEVANTADA o servo sustenta o peso do braço: cortar o pulso deixa a
// agulha cair no disco, então aqui tem que segurar.
// Na posição BAIXADA o lift está recolhido e normalmente não sustenta nada — o
// braço se apoia na própria agulha. É seguro cortar o pulso, e é exatamente aí
// que o zumbido incomoda, com a agulha no sulco.
// Se o seu lift for de mola (o servo empurra para baixo e a mola levanta),
// inverta: SERVO_HOLD_WHEN_DOWN = true.
static const bool SERVO_HOLD_WHEN_UP = false;
static const bool SERVO_HOLD_WHEN_DOWN = false;
static const unsigned long SERVO_RELEASE_DELAY_MS = 600;

// Decide a política de hold pela posição de destino, não por quem chamou.
// Era esse o furo: trackServo() (slider e botões da web) fixava hold=true, e o
// movimento de descida também passava hold=true, então o servo ficava
// energizado justamente durante a reprodução.
static bool holdAtAngle(float angle) {
  return (fabsf(angle - posicaoLiftMax) <= fabsf(angle - posicaoLiftMin))
             ? SERVO_HOLD_WHEN_UP
             : SERVO_HOLD_WHEN_DOWN;
}

// Motion state. currentServoPos/servoVel are owned by servoTask; the target and
// the profile limits are published by moveServo()/trackServo() under servoMux.
static portMUX_TYPE servoMux = portMUX_INITIALIZER_UNLOCKED;
static float currentServoPos = posicaoLiftMax;
static float servoVel = 0.0f; // °/s
static volatile float targetServoPos = posicaoLiftMax;
static volatile float servoVmax = SERVO_MANUAL_VMAX;
static volatile float servoAmax = SERVO_MANUAL_AMAX;
// Nasce em true só porque precisa de algum valor antes das preferências
// carregarem; o setup() sobrescreve com holdAtAngle() da posição de boot. Se
// ficasse fixo em true, o servo saía do boot energizado para sempre — zunindo —
// mesmo com as duas flags de hold em false.
static volatile bool servoHold = true;

// Durante o OTA não há por que manter o servo energizado: o loop fica faminto,
// ninguém vai comandar o lift, e o zumbido acompanha a atualização inteira.
static volatile bool servoSuspended = false;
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
  bool hold = holdAtAngle(angle);
  portENTER_CRITICAL(&servoMux);
  targetServoPos = angle;
  servoVmax = SERVO_MANUAL_VMAX;
  servoAmax = SERVO_MANUAL_AMAX;
  servoHold = hold;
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

    if (servoSuspended) {
      if (lastServoWriteUs >= 0) {
        oServo.release();
        lastServoWriteUs = -1;
      }
      continue;
    }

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

      if (!hold) {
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


// ===================== DIAGNÓSTICO DO MT6701 =====================
// MT6701::angleRead() da biblioteca faz `float angle = 0.0f`, chama o driver e
// DESCARTA o código de retorno. Em qualquer falha de I2C ela devolve 0.0 calado.
// Como 0° fica abaixo de tonearmAngleMin, um sensor mudo é lido pela lógica
// automática como "fim de disco" o tempo inteiro. Por isso a leitura passou a
// ser feita direto no barramento, com o erro na mão.
#define MT6701_REG_ANGLE_HI 0x03 // bits 13:6
#define MT6701_REG_ANGLE_LO 0x04 // bits 5:0, alinhados em 7:2

struct TonearmDiag {
  bool initOk = false;    // retorno de initializeI2C(), que era ignorado
  bool lastReadOk = false;
  uint8_t lastError = 0;  // código do Wire, ou 10 = sem resposta na leitura
  uint16_t raw = 0;       // 0..16383
  float angle = 0.0f;     // graus, sem filtro
  uint32_t reads = 0;
  uint32_t errors = 0;
  uint32_t consecutiveErrors = 0;
  unsigned long lastOkMs = 0;
  // Detecção de leitura travada: sensor sem ímã, ou lendo lixo constante,
  // devolve sempre o mesmo raw. Sem isso não dá para distinguir de um braço
  // legitimamente parado.
  uint16_t rawMin = 0xFFFF;
  uint16_t rawMax = 0;
  unsigned long windowStart = 0;
  uint16_t spanLastWindow = 0;
  uint16_t recoveries = 0; // quantas vezes o barramento precisou ser destravado
  uint8_t lastProbeErr = 255; // 255 = ainda não sondado
};
TonearmDiag tdiag;

// Acima disso o sensor é considerado fora do ar e a lógica automática é
// suspensa (se o prato estiver girando, o braço sobe e o motor para).
static const unsigned long SENSOR_TIMEOUT_MS = 1000;

// 0 = ok. 1..5 = código do Wire.endTransmission. 10 = endereço respondeu mas
// não veio byte nenhum.
static uint8_t mt6701ReadReg(uint8_t reg, uint8_t *out) {
  Wire.beginTransmission(MT6701_ADDR);
  Wire.write(reg);
  uint8_t err = Wire.endTransmission(false); // repeated start
  if (err != 0)
    return err;
  if (Wire.requestFrom((uint8_t)MT6701_ADDR, (uint8_t)1) != 1 ||
      !Wire.available())
    return 10;
  *out = Wire.read();
  return 0;
}

// Sonda de presença: uma transação de endereço com STOP. Custa ~0,13 ms mesmo
// quando ninguém responde (medido: a varredura dos 126 endereços leva 17 ms).
static uint8_t mt6701Probe() {
  Wire.beginTransmission(MT6701_ADDR);
  uint8_t err = Wire.endTransmission(true);
  tdiag.lastProbeErr = err;
  return err;
}

bool readTonearmAngle(float *angleOut) {
  uint8_t hi = 0, lo = 0;
  tdiag.reads++;

  // A leitura de registrador precisa de repeated start (endTransmission(false)
  // + requestFrom), mas essa transação combinada leva ~500 ms para desistir
  // quando não há ninguém no endereço — o setTimeOut(10) não vale nesse
  // caminho. Com duas por leitura, isso segurava o loop inteiro por 1007 ms,
  // medido no aparelho. A sonda barata resolve: se ninguém responde, sai antes
  // de encostar no caminho lento. Com o sensor presente custa 0,13 ms a mais.
  uint8_t err = mt6701Probe();
  if (err == 0)
    err = mt6701ReadReg(MT6701_REG_ANGLE_HI, &hi);
  if (err == 0)
    err = mt6701ReadReg(MT6701_REG_ANGLE_LO, &lo);

  if (err != 0) {
    tdiag.lastReadOk = false;
    tdiag.lastError = err;
    tdiag.errors++;
    tdiag.consecutiveErrors++;
    return false;
  }

  uint16_t raw = ((uint16_t)hi << 6) | (uint16_t)(lo >> 2);
  tdiag.raw = raw;
  tdiag.angle = raw * (360.0f / 16384.0f);
  tdiag.lastReadOk = true;
  tdiag.lastError = 0;
  tdiag.consecutiveErrors = 0;
  tdiag.lastOkMs = millis();

  if (raw < tdiag.rawMin)
    tdiag.rawMin = raw;
  if (raw > tdiag.rawMax)
    tdiag.rawMax = raw;
  if (millis() - tdiag.windowStart >= 2000) {
    tdiag.spanLastWindow =
        (tdiag.rawMax >= tdiag.rawMin) ? (tdiag.rawMax - tdiag.rawMin) : 0;
    tdiag.rawMin = raw;
    tdiag.rawMax = raw;
    tdiag.windowStart = millis();
  }

  *angleOut = tdiag.angle;
  return true;
}

// Barramento travado: se um escravo ficou no meio de uma transferência, ele
// segura o SDA em nível baixo e NENHUMA transação nova completa — todas vão até
// o timeout. Pulsar o SCL manualmente faz o escravo terminar o byte pendente e
// soltar a linha. É a receita padrão de recuperação de I2C.
void recoverI2CBus() {
  Wire.end();

  pinMode(tonearmPin_SCL, OUTPUT_OPEN_DRAIN);
  pinMode(tonearmPin_SDA, INPUT_PULLUP);
  digitalWrite(tonearmPin_SCL, HIGH);

  for (int i = 0; i < 9 && digitalRead(tonearmPin_SDA) == LOW; i++) {
    digitalWrite(tonearmPin_SCL, LOW);
    delayMicroseconds(5);
    digitalWrite(tonearmPin_SCL, HIGH);
    delayMicroseconds(5);
  }

  Wire.begin(tonearmPin_SDA, tonearmPin_SCL);
  Wire.setTimeOut(I2C_TIMEOUT_MS);
}

bool tonearmSensorOk() {
  return tdiag.lastOkMs != 0 && (millis() - tdiag.lastOkMs) < SENSOR_TIMEOUT_MS;
}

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
void setRPM(float rpm, bool verbose = true) {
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
  if (verbose)
    DEBUG_PRINTF("VACTUAL = %ld  (RPM = %.1f)\n", vactual, rpm);
}

// Energiza as bobinas sem girar. É o passo AT#1 do StealthChop2: o driver
// precisa ver o motor parado, na corrente de operação, para calibrar
// PWM_OFS_AUTO antes de começar a andar.
void holdStandstill() {
  driver.VACTUAL(0);
  digitalWrite(pinoEnable, LOW);
}

// IHOLD = IRUN (o default do TMCStepper é IHOLD = 0,5 × IRUN). O AT#1 do
// StealthChop2 calibra justamente durante o standstill, então a corrente parado
// tem que ser a mesma de operação — senão ele calibra para metade e a regulação
// sai errada assim que o motor começa a girar. Não custa consumo nenhum aqui:
// com o prato parado o driver é desabilitado por completo pelo pino EN.
void applyRunCurrent() { driver.rms_current(runCurrentMa, 1.0f); }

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

// ===================== AJUSTE FINO POR TELNET =====================
// A corrente e a frequência de PWM mais silenciosas dependem do motor, da fonte
// e da mecânica de cada montagem — não dá para acertar no código. Estes
// comandos deixam procurar o ponto ótimo com o prato girando e o medidor de
// espectro na mão, sem regravar o firmware a cada tentativa.
void onTelnetInput(String str) {
  str.trim();
  if (str.length() == 0)
    return;

  char cmd = str.charAt(0);
  String arg = str.substring(1);
  arg.trim();

  switch (cmd) {
  case 'i': { // corrente RMS de operação
    int mA = arg.toInt();
    if (mA < 100 || mA > 1200) {
      DEBUG_PRINT("Uso: i <100..1200>   corrente RMS em mA");
      break;
    }
    runCurrentMa = (uint16_t)mA;
    applyRunCurrent();
    if (!STEALTHCHOP2_TUNING)
      DEBUG_PRINT("AVISO: STEALTHCHOP2_TUNING=false. Neste modo o TMC2209 "
                  "ignora IRUN/IHOLD e a corrente vem do pwm_ofs — este ajuste "
                  "fica salvo mas nao tem efeito.");
    prefs.begin("config", false);
    prefs.putUShort("runCurrent", runCurrentMa);
    prefs.end();
    DEBUG_PRINTF("rms_current = %u mA (recalibra na proxima partida)\n",
                 runCurrentMa);
    break;
  }
  case 'p': { // corrente de PARTIDA (pico)
    int mA = arg.toInt();
    if (mA < 200 || mA > 1500) {
      DEBUG_PRINT("Uso: p <200..1500>   corrente de partida em mA");
      break;
    }
    startCurrentMa = (uint16_t)mA;
    prefs.begin("config", false);
    prefs.putUShort("startCurrent", startCurrentMa);
    prefs.end();
    DEBUG_PRINTF("corrente de partida = %u mA\n", startCurrentMa);
    break;
  }
  case 'f': { // frequência do chopper
    int f = arg.toInt();
    if (arg.length() == 0 || f < 0 || f > 3) {
      DEBUG_PRINT("Uso: f <0..3>   0=23kHz 1=35kHz 2=47kHz 3=58kHz @12MHz");
      break;
    }
    driver.pwm_freq((uint8_t)f);
    DEBUG_PRINTF("pwm_freq = %d\n", f);
    break;
  }
  case 's': { // como o StealthChop2 se calibrou
    uint8_t scaleSum = driver.pwm_scale_sum();
    int16_t scaleAuto = driver.pwm_scale_auto();
    uint8_t ofsAuto = driver.pwm_ofs_auto();
    uint8_t gradAuto = driver.pwm_grad_auto();
    DEBUG_PRINTF("PWM_SCALE_SUM=%u  PWM_SCALE_AUTO=%d  PWM_OFS_AUTO=%u  "
                 "PWM_GRAD_AUTO=%u\n",
                 scaleSum, scaleAuto, ofsAuto, gradAuto);
    DEBUG_PRINTF("cruzeiro=%u mA  partida=%u mA  RPM=%.3f  motorLigado=%d  "
                 "spinup=%d\n",
                 runCurrentMa, startCurrentMa, currentRPM, motorLigado,
                 (int)spinupState);
    // Datasheet: com PWM_SCALE_SUM saturado o regulador não tem margem para
    // corrigir a forma de onda, e o motor fica ruidoso por isso mesmo.
    if (scaleSum >= 255)
      DEBUG_PRINT("AVISO: PWM_SCALE_SUM saturado. VM baixa demais ou corrente "
                  "alta demais para o StealthChop regular.");
    break;
  }
  default:
    DEBUG_PRINT("Comandos: i <mA> cruzeiro | p <mA> partida | f <0-3> | "
                "s (status StealthChop2)");
  }
}

void toggleMotor(bool ligar = false) {
  // O movimento do lift é comandado primeiro: quanto antes o servoTask receber
  // o alvo, antes a rampa começa. As transações UART do driver abaixo levam
  // alguns ms cada e não devem ficar na frente do braço.
  if (ligar) {
    // Cancela shutdown pendente se estiver ligando
    motorShutdownActive = false;

    // A descida fica pendente: quem dispara é a máquina de partida, quando o
    // prato já estiver na rotação.
    liftDescentPending = true;
    motorOnTime = millis();

    int8_t result = driver.test_connection();
    if (result == 0) {
      DEBUG_PRINT("SUCESSO: UART comunicando!");
    } else {
      DEBUG_PRINTF("ERRO: Falha na comunicação (Código: %d)\n", result);
      DEBUG_PRINT("Verifique: 1. Alimentação VMOT (12V) ligada? 2. Resistor de "
                  "1k? 3. Pinos TX/RX invertidos?");
      digitalWrite(pinoEnable, HIGH);
    }

    // Partida na corrente de pico e em SpreadCycle. O StealthChop é ótimo em
    // regime, mas entrega pouco torque em baixa rotação — justamente onde os
    // 740 g de acrílico precisam de mais. SpreadCycle dá o torque para arrancar;
    // como isso acontece antes da agulha encostar, o ruído extra não vai parar
    // no disco. Volta para StealthChop assim que o prato chega na rotação.
    // Boost de corrente e SpreadCycle só têm sentido com a regulação ligada:
    // sem ela o rms_current não faz nada, e trocar o chopper mexeria num regime
    // de corrente que já estava calibrado pelo pwm_ofs.
    if (STEALTHCHOP2_TUNING) {
      driver.rms_current(startCurrentMa, 1.0f);
      if (SPINUP_USE_SPREADCYCLE)
        driver.en_spreadCycle(true);
    }

    currentRPM = 0.0f;
    isRamping = false;
    holdStandstill(); // AT#1 já na corrente de partida
    spinupState = SPINUP_STANDSTILL;
    spinupTime = millis();

  } else {
    // Cancela partida pendente se estiver desligando. Se ela foi abortada no
    // meio, o driver pode ter ficado em SpreadCycle e na corrente de pico.
    if (spinupState != SPINUP_IDLE) {
      if (STEALTHCHOP2_TUNING) {
        driver.en_spreadCycle(false);
        applyRunCurrent();
      }
      spinupState = SPINUP_IDLE;
    }
    isRamping = false;
    liftDescentPending = false;

    moveServo(posicaoLiftMax, tempoSubidaDesligarMs, SERVO_HOLD_WHEN_UP);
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

  rampStartRPM = currentRPM;
  rampStartMs = millis();
  rampDurationMs = (unsigned long)(accelTimeSeconds * 1000.0f);

  isRamping = true;
  lastRampUpdate = 0;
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
        // Arrastar o slider: seguimento contínuo, com limite de velocidade
        // fixo. Aqui o alvo muda a cada instante e o movimento precisa
        // acompanhar o dedo.
        float novaPos = doc["val"].as<float>();
        if (novaPos >= posicaoLiftMax && novaPos <= posicaoLiftMin) {
          trackServo(novaPos);
        }
      } else if (cmd == "lift") {
        // Botões de subir/descer: é o MESMO movimento que o automático faz, e
        // agora usa os mesmos tempos configurados. Antes eles caíam no
        // trackServo do slider, com um limite genérico de 35°/s que não tinha
        // relação nenhuma com o tempoSubida/tempoDescida ajustados — por isso
        // pareciam ir direto para a posição.
        String dir = doc["val"].as<String>();
        if (dir == "up") {
          moveServo(posicaoLiftMax, tempoSubidaDesligarMs, SERVO_HOLD_WHEN_UP);
          posicaoLift = true;
        } else if (dir == "down") {
          moveServo(posicaoLiftMin, tempoDescidaLigarMs, SERVO_HOLD_WHEN_DOWN);
          posicaoLift = false;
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
  // driver.mstep_reg_select(1);  // já feito dentro de driver.begin()
  driver.microsteps(MICROSTEPS);
  driver.I_scale_analog(false); // Usa corrente via UART (não potenciômetro)

  driver.en_spreadCycle(
      false); // DESLIGA SpreadCycle (obrigatório para Stealth)

  if (STEALTHCHOP2_TUNING) {
    // StealthChop2 de verdade: regula a corrente em malha fechada pela back-EMF
    // e faz o rms_current valer. No papel é mais silencioso — corrige o
    // desequilíbrio entre as fases que aparecia como o pico de ~56 Hz.
    // Na prática, nesta montagem, derrubou o torque (ver o comentário da flag).
    driver.pwm_autoscale(true);
    driver.pwm_autograd(true); // só tem efeito com pwm_autoscale=1
    // Pontos de partida do autotune (defaults de reset do TMC2209).
    driver.pwm_ofs(36);
    driver.pwm_grad(14);
    // fPWM = fCLK * 2/683 = 35 kHz. Mais resolução de corrente que os 47 kHz
    // do pwm_freq=2, o que deixa a senoide mais limpa.
    driver.pwm_freq(1);
    applyRunCurrent();
  } else {
    // Configuração original, a que funcionava neste toca-discos.
    // Atenção: com pwm_autoscale(false) o datasheet é explícito — "the current
    // settings IRUN and IHOLD have no influence". Ou seja, rms_current() e os
    // comandos "i"/"p" do telnet NÃO fazem efeito neste modo; quem manda na
    // corrente é o pwm_ofs. Para mexer em corrente, ligue STEALTHCHOP2_TUNING.
    driver.pwm_autoscale(false);
    driver.pwm_freq(2);
    driver.pwm_ofs(150);
    driver.pwm_grad(4);
    driver.pwm_autograd(true);
    driver.rms_current(RMS_CURRENT_MA);
  }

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
    telnet.onInputReceived(onTelnetInput);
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

  // Diagnóstico do sensor do braço. Inclui uma varredura do barramento, que é
  // o que responde na hora se o chip está no endereço esperado, em outro, ou
  // simplesmente ausente (fiação/pull-ups).
  server.on("/diag", HTTP_GET, []() {
    JsonDocument doc;

    // Sem tráfego I2C aqui. A sonda ao vivo que existia custava ~1000 ms com o
    // barramento travado, e como esta rota é consultada de forma periódica pela
    // interface, o próprio diagnóstico virava a causa da lentidão que ele
    // deveria explicar. O resultado vem da última sonda do ciclo de leitura.
    doc["addr"] = MT6701_ADDR;
    doc["ack"] = (tdiag.lastProbeErr == 0);
    doc["ackErr"] = tdiag.lastProbeErr;
    doc["initOk"] = tdiag.initOk;
    doc["ok"] = tdiag.lastReadOk;
    doc["err"] = tdiag.lastError;
    doc["raw"] = tdiag.raw;
    doc["angleRaw"] = tdiag.angle;
    doc["angleFiltered"] = tonearmAngle;
    doc["reads"] = tdiag.reads;
    doc["errors"] = tdiag.errors;
    doc["consecErrors"] = tdiag.consecutiveErrors;
    doc["sinceOkMs"] = tdiag.lastOkMs ? (long)(millis() - tdiag.lastOkMs) : -1;
    doc["span"] = tdiag.spanLastWindow;
    doc["recoveries"] = tdiag.recoveries;
    doc["sda"] = tonearmPin_SDA;
    doc["scl"] = tonearmPin_SCL;
    doc["tonearmMin"] = tonearmAngleMin;
    doc["tonearmMax"] = tonearmAngleMax;
    doc["servoPos"] = posicaoServo;
    doc["servoTarget"] = targetServoPos;
    // lastServoWriteUs < 0 significa que o pulso foi cortado: é assim que se
    // confirma que o servo está solto em vez de energizado e zunindo, sem
    // depender de ouvir o aparelho.
    doc["servoEnergizado"] = (lastServoWriteUs >= 0);
    doc["servoHold"] = servoHold;
    doc["motorLigado"] = motorLigado;
    doc["manualOp"] = manualOperation;
    doc["finalDisco"] = finalDisco;
    doc["uptimeS"] = (uint32_t)(millis() / 1000);

    // Saúde do firmware — é o que responde "por que a interface ficou lenta".
    doc["loopMaxMs"] = loopMaxUsReported / 1000.0;
    doc["loopHz"] = loopHz;
    JsonObject ph = doc["phaseMs"].to<JsonObject>();
    ph["ws"] = phWs.reported / 1000.0;
    ph["http"] = phHttp.reported / 1000.0;
    ph["telnet"] = phTelnet.reported / 1000.0;
    ph["ota"] = phOta.reported / 1000.0;
    ph["broadcast"] = phBroadcast.reported / 1000.0;
    ph["thermal"] = phThermal.reported / 1000.0;
    ph["sensor"] = phSensor.reported / 1000.0;
    doc["heap"] = ESP.getFreeHeap();
    doc["heapMin"] = ESP.getMinFreeHeap();
    doc["wsClients"] = webSocket.connectedClients();
    doc["rssi"] = WiFi.RSSI();
    // A modal de wifi mostra a rede atual quando este campo existe; sem ele a
    // linha simplesmente não aparece, então o filesystem novo continua
    // funcionando sobre firmware antigo.
    doc["ssid"] = WiFi.isConnected() ? WiFi.SSID() : String("");

    // A varredura do barramento NÃO entra aqui: são 126 transações, ~60 ms com
    // o barramento sadio e vários segundos com ele travado. Como esta rota é
    // consultada de forma periódica pela interface, isso sozinho engasgava o
    // servidor. Ficou em /i2cscan, sob demanda.

    String json;
    serializeJson(doc, json);
    server.send(200, "application/json", json);
  });

  // Varredura do barramento, sob demanda (botão na modal de diagnóstico).
  // Cara por natureza — não deve ser chamada em laço.
  server.on("/i2cscan", HTTP_GET, []() {
    JsonDocument doc;
    JsonArray scan = doc["i2cScan"].to<JsonArray>();
    // Com o barramento travado cada endereço custa o timeout inteiro; sem
    // prazo, varrer 126 endereços prenderia o aparelho por minutos.
    unsigned long t0 = millis();
    uint8_t last = 0;
    bool aborted = false;
    for (uint8_t a = 1; a < 127; a++) {
      if (millis() - t0 > 2000) {
        aborted = true;
        break;
      }
      last = a;
      Wire.beginTransmission(a);
      if (Wire.endTransmission(true) == 0)
        scan.add(a);
    }
    doc["scanMs"] = millis() - t0;
    doc["aborted"] = aborted;
    doc["scannedUpTo"] = last;
    String json;
    serializeJson(doc, json);
    server.send(200, "application/json", json);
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
  // NÃO habilitar enableHeartbeat() nesta versão da biblioteca. Em
  // WebSocketsServer.cpp a conexão nasce com lastPing=millis() e
  // pongReceived=false, e handleHBTimeout() conta timeout sempre que
  // pongReceived é falso e passou pongTimeout — sem checar se algum ping
  // chegou a ser enviado. Ou seja, toda conexão nova já começa acumulando
  // timeout fantasma, e num loop lento isso vira desconexão em ciclo: a
  // interface conecta, cai, reconecta e nunca chega a responder comando nenhum.
  // O problema de slots ocupados por clientes mortos que isso tentava resolver
  // era hipótese, não medição — "Clientes WebSocket" no /diag mostra se ele
  // existe de verdade antes de tentar de novo.

  DEBUG_PRINT("Websocket...OK");

  ArduinoOTA.onStart([]() {
    atualizando = true;
    digitalWrite(pinoEnable, HIGH); // desliga o motor de passo
    servoSuspended = true;          // e corta o pulso do servo
  });
  ArduinoOTA.onError([](ota_error_t) {
    // Atualização abortada: o aparelho continua rodando, então o lift volta.
    servoSuspended = false;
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
  runCurrentMa = prefs.getUShort("runCurrent", RMS_CURRENT_MA);
  startCurrentMa = prefs.getUShort("startCurrent", 1000);

  prefs.end();

  // O driver foi configurado antes da NVS estar disponível: reaplica a corrente
  // que ficou salva do último ajuste.
  // Só reaplica quando a regulação está ligada: no modo original o
  // rms_current não tem efeito sobre a corrente, e usar um multiplicador de
  // hold diferente do padrão seria mudar o comportamento sem necessidade.
  if (STEALTHCHOP2_TUNING)
    applyRunCurrent();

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
  // A posição de boot é a levantada, então quem decide é SERVO_HOLD_WHEN_UP.
  // Com ele em false o servo assenta e solta o pulso, em vez de ficar segurando
  // (e zunindo) enquanto o toca-discos está parado.
  servoHold = holdAtAngle(currentServoPos);

  xTaskCreate(servoTask, "servo", 3072, nullptr, 3, nullptr);
  DEBUG_PRINT("Servo task...OK");
#endif
  // Serial.println("Início setup - antes de Wire");



Wire.begin(tonearmPin_SDA, tonearmPin_SCL); // SDA, SCL
  Wire.setTimeOut(I2C_TIMEOUT_MS);

#if (defined(CONFIG_IDF_TARGET_ESP32C3) || defined(ARDUINO_ESP32C3_DEV))
  // O retorno era descartado: se a inicialização falhasse, nada indicava isso.
  tdiag.initOk = tonearm.initializeI2C(&Wire);
  DEBUG_PRINTF("MT6701 initializeI2C: %s\n", tdiag.initOk ? "OK" : "FALHOU");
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
  // Medição do tempo de volta do loop, para o /diag.
  unsigned long nowUs = micros();
  if (loopLastStart) {
    uint32_t dt = (uint32_t)(nowUs - loopLastStart);
    if (dt > loopMaxUs)
      loopMaxUs = dt;
  }
  loopLastStart = nowUs;
  loopCount++;
  if (millis() - loopWindowStart >= 1000) {
    loopWindowStart = millis();
    loopMaxUsReported = loopMaxUs;
    loopHz = loopCount;
    loopMaxUs = 0;
    loopCount = 0;
    rollPhase(phWs);
    rollPhase(phHttp);
    rollPhase(phTelnet);
    rollPhase(phOta);
    rollPhase(phBroadcast);
    rollPhase(phThermal);
    rollPhase(phSensor);
    rollPhase(phMotor);
  }

  TIME_PHASE(phWs, webSocket.loop());

  // Rede de segurança: se a partida emperrar (UART caiu, rampa não completou),
  // o braço não pode ficar preso no ar para sempre esperando um evento que não
  // vem. Passado o tempo limite, desce assim mesmo.
  if (liftDescentPending &&
      millis() - motorOnTime >= LIFT_DESCENT_FALLBACK_MS) {
    DEBUG_PRINT("Partida nao concluiu no tempo esperado; descendo o braco.");
    moveServo(posicaoLiftMin, tempoDescidaLigarMs, SERVO_HOLD_WHEN_DOWN);
    posicaoLift = false;
    liftDescentPending = false;
  }

  // Máquina de partida do motor.
  switch (spinupState) {
  case SPINUP_STANDSTILL:
    if (millis() - spinupTime >= STEALTH_STANDSTILL_MS) {
      startRampTo(targetRPM, SPINUP_RAMP_S);
      spinupState = SPINUP_RAMP;
    }
    break;

  case SPINUP_RAMP:
    if (!isRamping) {
      // Na rotação: sai do SpreadCycle (barulhento) e volta para o StealthChop,
      // ainda na corrente de pico enquanto o prato estabiliza.
      if (STEALTHCHOP2_TUNING)
        driver.en_spreadCycle(false);
      // Agora sim a agulha pode descer, com o prato já na velocidade final.
      if (liftDescentPending) {
        moveServo(posicaoLiftMin, tempoDescidaLigarMs, SERVO_HOLD_WHEN_DOWN);
        posicaoLift = false;
        liftDescentPending = false;
      }
      spinupState = SPINUP_SETTLE;
      spinupTime = millis();
    }
    break;

  case SPINUP_SETTLE:
    if (millis() - spinupTime >= SPINUP_SETTLE_MS) {
      if (!STEALTHCHOP2_TUNING) {
        spinupState = SPINUP_IDLE; // sem regulação não há corrente para baixar
        break;
      }
      taperCurrentMa = startCurrentMa;
      spinupState = SPINUP_TAPER;
      spinupTime = millis();
    }
    break;

  case SPINUP_TAPER:
    // Descida em degraus de 25 mA a cada 60 ms. Cortar de 1000 para 700 de uma
    // vez dá um degrau de torque que se ouve no disco; assim a transição some.
    if (millis() - spinupTime >= TAPER_STEP_MS) {
      spinupTime = millis();
      if (taperCurrentMa <= runCurrentMa + TAPER_STEP_MA) {
        applyRunCurrent();
        spinupState = SPINUP_IDLE;
        DEBUG_PRINTF("Partida concluida: corrente de cruzeiro %u mA\n",
                     runCurrentMa);
      } else {
        taperCurrentMa -= TAPER_STEP_MA;
        driver.rms_current(taperCurrentMa, 1.0f);
      }
    }
    break;

  default:
    break;
  }

  // Serviço da rampa de velocidade (antes isRamping era setado por
  // startRampTo() e nunca consumido por ninguém — a rampa não existia).
  if (isRamping && millis() - lastRampUpdate >= RAMP_INTERVAL_MS) {
    lastRampUpdate = millis();
    unsigned long elapsed = millis() - rampStartMs;

    if (elapsed >= rampDurationMs) {
      currentRPM = targetRPMSet;
      isRamping = false;
      setRPM(currentRPM); // último passo com log
    } else {
      // Posição na rampa vem do relógio: mesmo que o loop engasgue, a partida
      // termina no tempo previsto em vez de esticar junto.
      float p = (float)elapsed / (float)rampDurationMs;
      currentRPM = rampStartRPM + (targetRPMSet - rampStartRPM) * p;
      // setRPM(0) significa PARAR e desabilita o driver pelo pino EN. No
      // primeiro passo da rampa o tempo decorrido é zero e o valor calculado
      // dá exatamente 0, então vai um piso mínimo para não desligar o motor
      // logo no instante em que ele deveria começar a girar.
      setRPM(currentRPM < 0.5f ? 0.5f : currentRPM, false);
    }
  }

  // Desliga o motor após o tempo de subida do servo (não-bloqueante)
  if (motorShutdownActive && (millis() - motorShutdownTime >= motorShutdownDelayMs)) {
    setRPM(0);
    currentRPM = 0.0f;
    motorShutdownActive = false;
  }

  // O lift agora roda em servoTask(), num tick fixo de 20 ms, independente da
  // latência variável deste loop.

  if (millis() - lastStatusUpdate > 200) {
    lastStatusUpdate = millis();
    TIME_PHASE(phBroadcast, broadcastStatus());
  }

  TIME_PHASE(phOta, ArduinoOTA.handle());
  TIME_PHASE(phHttp, server.handleClient());
  TIME_PHASE(phTelnet, telnet.loop()); // Mantém o Telnet vivo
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
  // Com o sensor falhando, espaça as tentativas: cada transação travada custa
  // até I2C_TIMEOUT_MS, e a 50 leituras por segundo isso consome o loop inteiro
  // — que é o servidor web parando de responder.
  unsigned long anglePeriod = ANGLE_READ_INTERVAL_MS;
  if (tdiag.consecutiveErrors >= SENSOR_FAIL_GIVEUP_AFTER)
    anglePeriod = ANGLE_GIVEUP_INTERVAL_MS;
  else if (tdiag.consecutiveErrors >= SENSOR_FAIL_BACKOFF_AFTER)
    anglePeriod = ANGLE_RETRY_INTERVAL_MS;

  if (millis() - lastAngleRead >= anglePeriod) {
    lastAngleRead = millis();

    float leitura;
#if (defined(CONFIG_IDF_TARGET_ESP32S3) || defined(ARDUINO_ESP32S3_DEV))
    leitura = tonearm.getAngleDegrees();
    bool leituraOk = true;
#else
    bool leituraOk;
    TIME_PHASE(phSensor, leituraOk = readTonearmAngle(&leitura));
#endif

    // Numa falha de leitura o ângulo anterior é mantido. O que NÃO pode
    // acontecer é a falha entrar no filtro como 0°, que era o que a
    // angleRead() da biblioteca fazia.
    if (leituraOk) {
      if (!angleFilterReady) {
        tonearmAngle = leitura;
        angleFilterReady = true;
      } else {
        tonearmAngle += ANGLE_FILTER_ALPHA * (leitura - tonearmAngle);
      }
    } else if (tdiag.lastError == 5 &&
               millis() - lastI2CRecover >= I2C_RECOVER_INTERVAL_MS) {
      // Erro 5 do Wire é timeout: o barramento está preso, não apenas vazio
      // (endereço ausente devolve NACK, que é o erro 2 e é rápido). O guard
      // anterior olhava digitalRead(SDA), mas com os pinos entregues ao
      // periférico I2C essa leitura não reflete a linha — a recuperação nunca
      // disparava.
      lastI2CRecover = millis();
      tdiag.recoveries++;
      DEBUG_PRINT("Barramento I2C travado (timeout); tentando destravar.");
      recoverI2CBus();
    }
  }

  //DEBUG_PRINTF("angulo tonearm: %.1f\n", tonearmAngle); // Mantenha para
  // debug

  // Sensor mudo: a lógica AUTOMÁTICA não tem em que se basear, então o prato
  // para. Em modo manual quem manda é o usuário — o sensor não decide nada, e
  // derrubar o motor aqui só atrapalha (era o que estava acontecendo: com o
  // MT6701 sem responder, ligar em manual desligava sozinho no mesmo instante).
  static bool sensorFaultReported = false;
  if (!tonearmSensorOk()) {
    if (!sensorFaultReported) {
      DEBUG_PRINTF("SENSOR MT6701 SEM RESPOSTA (erro Wire=%u, %lu falhas "
                   "seguidas). Automatico suspenso; manual segue livre.\n",
                   tdiag.lastError, (unsigned long)tdiag.consecutiveErrors);
      sensorFaultReported = true;
    }
    if (motorLigado && !manualOperation)
      toggleMotor(false);
  } else if (sensorFaultReported) {
    DEBUG_PRINT("Sensor MT6701 voltou a responder.");
    sensorFaultReported = false;
  }

  if (!manualOperation && tonearmSensorOk()) {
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

  TIME_PHASE(phThermal, checkThermalStatus());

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
