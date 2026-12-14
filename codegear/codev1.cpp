// Teste da Ponte H (ESP32) com controle de Xbox Series S via Bluetooth (BLE)
//
// Biblioteca necessaria (Gerenciador de Bibliotecas da Arduino IDE):
//   - XboxSeriesXControllerESP32_asukiaaa  (instala a NimBLE-Arduino junto)
//
// Controles:
//   Analogico esquerdo (vertical)  -> Motor 1 (Canal A)
//   Analogico direito  (vertical)  -> Motor 2 (Canal B)
//   Botao B                        -> parada de emergencia
//   Botao A                        -> ambos motores a frente em velocidade fixa
//
// Se o motor girar ao contrario do esperado, mude INVERTER_Y para true/false.

#include <XboxSeriesXControllerESP32_asukiaaa.hpp>

XboxSeriesXControllerESP32_asukiaaa::Core xboxController;

// Canal A (Motor 1)
const int ENA = 13; // Fio cinza
const int IN1 = 12; // Fio roxo
const int IN2 = 14; // Fio azul

// Canal B (Motor 2)
const int IN3 = 27; // Fio verde
const int IN4 = 26; // Fio amarelo
const int ENB = 25; // Fio laranja

const bool INVERTER_Y = true;      // no controle, "cima" costuma ser valor baixo
const int ZONA_MORTA = 6000;       // evita o motor tremer com o analogico parado (0..32768)
const int CENTRO = 32768;          // valor do analogico em repouso (0..65535)
const unsigned long TIMEOUT_MS = 500; // para os motores se perder sinal do controle
const int PWM_MIN = 110;           // velocidade minima para o motor vencer a inercia (ajuste se precisar)

unsigned long ultimoSinal = 0;

// Converte o valor do analogico (0..65535) em velocidade com sinal (-255..255)
int analogicoParaVelocidade(uint16_t valor) {
  long delta = (long)valor - CENTRO;
  if (INVERTER_Y) delta = -delta;

  if (abs(delta) < ZONA_MORTA) return 0;

  long vel = map(abs(delta), ZONA_MORTA, CENTRO, PWM_MIN, 255);
  vel = constrain(vel, 0, 255);
  return (delta > 0) ? (int)vel : -(int)vel;
}

void moverMotor(int pinoEN, int pinoA, int pinoB, int velocidade) {
  if (velocidade > 0) {
    digitalWrite(pinoA, HIGH);
    digitalWrite(pinoB, LOW);
  } else if (velocidade < 0) {
    digitalWrite(pinoA, LOW);
    digitalWrite(pinoB, HIGH);
  } else {
    digitalWrite(pinoA, LOW);
    digitalWrite(pinoB, LOW);
  }
  analogWrite(pinoEN, abs(velocidade));
}

void pararMotores() {
  moverMotor(ENA, IN1, IN2, 0);
  moverMotor(ENB, IN3, IN4, 0);
}

void setup() {
  Serial.begin(115200);

  pinMode(ENA, OUTPUT);
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);
  pinMode(ENB, OUTPUT);
  pararMotores();

  Serial.println("Procurando controle Xbox... coloque-o em modo de pareamento.");
  xboxController.begin();
}

void loop() {
  xboxController.onLoop();

  if (xboxController.isConnected()) {
    if (xboxController.isWaitingForFirstNotification()) {
      Serial.println("Conectado, aguardando primeiro dado...");
    } else {
      ultimoSinal = millis();

      // Botao B = parada de emergencia
      if (xboxController.xboxNotif.btnB) {
        pararMotores();
        Serial.println("PARADA (B)");
      }
      // Botao A = os dois motores a frente, velocidade fixa
      else if (xboxController.xboxNotif.btnA) {
        moverMotor(ENA, IN1, IN2, 200);
        moverMotor(ENB, IN3, IN4, 200);
        Serial.println("A: ambos a frente (200)");
      }
      // Controle normal pelos analogicos
      else {
        int velA = analogicoParaVelocidade(xboxController.xboxNotif.joyLVert);
        int velB = analogicoParaVelocidade(xboxController.xboxNotif.joyRVert);

        moverMotor(ENA, IN1, IN2, velA);
        moverMotor(ENB, IN3, IN4, velB);

        static unsigned long ultimoPrint = 0;
        if (millis() - ultimoPrint > 200) {
          ultimoPrint = millis();
          Serial.printf("Motor 1: %4d | Motor 2: %4d\n", velA, velB);
        }
      }
    }
  } else {
    // Sem controle conectado: motores parados
    pararMotores();
    if (xboxController.getCountFailedConnection() > 2) {
      Serial.println("Falha ao conectar, reiniciando...");
      ESP.restart();
    }
  }

  // Seguranca: se parou de receber dados, desliga os motores
  if (millis() - ultimoSinal > TIMEOUT_MS) {
    pararMotores();
  }

  delay(10);
}