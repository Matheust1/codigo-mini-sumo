// Teste da Ponte H (ESP32) com controle Xbox Series S via Bluetooth (BLE)
//
// Biblioteca necessária (Gerenciador de Bibliotecas da Arduino IDE):
//   - XboxSeriesXControllerESP32_asukiaaa
//
// Controles:
//   Gatilho direito (RT) -> aceleração para a frente
//   Gatilho esquerdo (LT) -> ré
//   Joystick esquerdo para esquerda/direita -> direção
//   Botão B -> parada de emergência
//   Botão A -> ambos os motores à frente em velocidade fixa
//
// Se o sentido das curvas ficar invertido, altere INVERTER_X.
// Se RT fizer o robô andar para trás, altere INVERTER_ACEL.

#include <XboxSeriesXControllerESP32_asukiaaa.hpp>

XboxSeriesXControllerESP32_asukiaaa::Core xboxController;

// Canal A (Motor 1)
const int ENA = 14;
const int IN1 = 26;
const int IN2 = 27;

// Canal B (Motor 2)
const int IN3 = 33;
const int IN4 = 25;
const int ENB = 32;

const bool INVERTER_X = false;     // Mude para true se as curvas ficarem invertidas
const bool INVERTER_ACEL = false;  // Mude para true se RT/LT ficarem invertidos

const int ZONA_MORTA = 6000;       // Zona morta do joystick (eixo 0..65535)
const int CENTRO = 32768;          // Centro aproximado do eixo (0..65535)
const int GATILHO_MAX = 1023;      // Valor máximo dos gatilhos (0..1023)
const int GATILHO_ZONA_MORTA = 40; // Ignora pressão leve nos gatilhos
const int PWM_MIN = 110;           // PWM mínimo para vencer a inércia dos motores
const unsigned long TIMEOUT_MS = 500;

unsigned long ultimoSinal = 0;

// Converte um gatilho (0..1023) em velocidade de 0 a 255.
int lerGatilho(uint16_t valor) {
  if (valor < GATILHO_ZONA_MORTA) {
    return 0;
  }

  int velocidade = map(
    valor,
    GATILHO_ZONA_MORTA,
    GATILHO_MAX,
    PWM_MIN,
    255
  );

  return constrain(velocidade, PWM_MIN, 255);
}

// Converte o eixo horizontal do joystick em direção de -255 a 255.
// Aqui não se aplica PWM_MIN: a direção é uma correção sobre a aceleração.
int lerDirecao(uint16_t valor, bool inverter) {
  long delta = (long)valor - CENTRO;

  if (inverter) {
    delta = -delta;
  }

  int magnitude = abs(delta);

  if (magnitude < ZONA_MORTA) {
    return 0;
  }

  magnitude = constrain(magnitude, ZONA_MORTA, CENTRO);

  int direcao = map(magnitude, ZONA_MORTA, CENTRO, 0, 255);

  return (delta > 0) ? direcao : -direcao;
}

// Mistura aceleração e direção para controlar os dois motores.
// Aceleração positiva: frente. Aceleração negativa: ré.
// Direção positiva: curva para a direita.
void misturarMotores(int aceleracao, int direcao, int &motorA, int &motorB) {
  motorA = aceleracao + direcao;
  motorB = aceleracao - direcao;

  // Mantém a proporção entre os motores e limita o PWM a -255..255.
  int maior = max(abs(motorA), abs(motorB));

  if (maior > 255) {
    motorA = (long)motorA * 255 / maior;
    motorB = (long)motorB * 255 / maior;
  }

  // Evita PWM abaixo do mínimo quando o motor deveria girar.
  if (motorA != 0 && abs(motorA) < PWM_MIN) {
    motorA = (motorA > 0) ? PWM_MIN : -PWM_MIN;
  }
  if (motorB != 0 && abs(motorB) < PWM_MIN) {
    motorB = (motorB > 0) ? PWM_MIN : -PWM_MIN;
  }
}

void moverMotor(int pinoEN, int pinoA, int pinoB, int velocidade) {
  velocidade = constrain(velocidade, -255, 255);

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
      // Ainda não chegaram dados do controle: mantém os motores parados.
      pararMotores();
    } else {
      ultimoSinal = millis();

      // Botão B: parada de emergência.
      if (xboxController.xboxNotif.btnB) {
        pararMotores();
        Serial.println("PARADA (B)");
      }
      // Botão A: ambos os motores para a frente em velocidade fixa.
      else if (xboxController.xboxNotif.btnA) {
        moverMotor(ENA, IN1, IN2, 200);
        moverMotor(ENB, IN3, IN4, 200);
        Serial.println("A: ambos a frente (200)");
      }
      // Gatilhos aceleram (RT) e dão ré (LT); joystick esquerdo vira.
      else {
        int frente = lerGatilho(xboxController.xboxNotif.trigRT);
        int re     = lerGatilho(xboxController.xboxNotif.trigLT);

        int aceleracao = frente - re;

        if (INVERTER_ACEL) {
          aceleracao = -aceleracao;
        }

        int direcao = lerDirecao(
          xboxController.xboxNotif.joyLHori,
          INVERTER_X
        );

        int velA;
        int velB;

        misturarMotores(aceleracao, direcao, velA, velB);

        moverMotor(ENA, IN1, IN2, velA);
        moverMotor(ENB, IN3, IN4, velB);

        static unsigned long ultimoPrint = 0;

        if (millis() - ultimoPrint > 200) {
          ultimoPrint = millis();
          Serial.printf("RT: %4d | LT: %4d | Motor 1: %4d | Motor 2: %4d\n",
                        xboxController.xboxNotif.trigRT,
                        xboxController.xboxNotif.trigLT,
                        velA, velB);
        }
      }
    }
  } else {
    // Sem controle conectado: motores parados.
    pararMotores();

    if (xboxController.getCountFailedConnection() > 2) {
      Serial.println("Falha ao conectar, reiniciando...");
      ESP.restart();
    }
  }

  // Segurança: para os motores se deixar de receber dados.
  if (millis() - ultimoSinal > TIMEOUT_MS) {
    pararMotores();
  }

  delay(10);
}
