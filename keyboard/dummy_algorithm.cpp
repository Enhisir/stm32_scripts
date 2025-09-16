#include "AnalogIn.h"
#include "CellularUtil.h"
#include "DigitalIn.h"
#include "DigitalOut.h"
#include "PinNamesTypes.h"
#include "inttypes.h"
#include "mbed.h"
#include "mbed_thread.h"
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <vector>

#define SEQUENCE_LENGTH 4
#define BUTTON_PRESSED_THREADSLEEP 125
#define BUTTON_CHECK_TIMESKIP 10
#define BUTTONS_INACTIVE_TRIGGER 5
#define DEFAULT_THREADSLEEP 100
#define TIMESTAMP_NONE -1

enum class ButtonPressed {
  NoButtonPressed = 0,
  First = 1,
  Second = 2,
  Third = 3,
  Fourth = 4
};

DigitalIn firstButton(A4);
DigitalIn secondButton(A5);
DigitalIn thirdButton(D2);
DigitalIn fourthButton(D7);

// Реле на D6
DigitalOut relay(D6);

// Светодиод на D13
DigitalOut led(LED1);

// Временная метка, когда нажата последняя клавиша
uint64_t buttonLastClicked;

// Флажок открытия замка, нужен для игнорирования проверок
// (на самом деле я уверен, что он не нужен)
bool lockIsOpen;

void printVector(const vector<ButtonPressed> &buttons) {
  printf("[");
  for (size_t i = 0; i < buttons.size(); i++) {
    printf("%d", buttons[i]);
    if (i < buttons.size() - 1) {
      printf(", ");
    }
  }
  printf("]\n");
}

void init_buttons() {
  firstButton.mode(PullNone);
  secondButton.mode(PullNone);
  thirdButton.mode(PullNone);
  fourthButton.mode(PullNone);
}

// Правильная последовательность кнопок;
// Заполняется только при инициализации
std::vector<ButtonPressed> rightButtonsSequence;

// Текущие нажатые кнопки
std::vector<ButtonPressed> currentButtonsPressed;

void setupLock(const ButtonPressed seq[], size_t length) {
  rightButtonsSequence.insert(rightButtonsSequence.end(), seq, seq + length);
}

// Проверяет, нажата ли какая-то из клавиш, и возвращает ее.
ButtonPressed isButtonPressed() {
  if (firstButton == 0) {
    buttonLastClicked = get_ms_count();
    thread_sleep_for(BUTTON_PRESSED_THREADSLEEP);
    while (true) {
      if (firstButton == 1) {
        break;
      }
      thread_sleep_for(BUTTON_CHECK_TIMESKIP);
    }
    return ButtonPressed::First;
  } else if (secondButton == 0) {
    buttonLastClicked = get_ms_count();
    thread_sleep_for(BUTTON_PRESSED_THREADSLEEP);
    while (true) {
      if (secondButton == 1) {
        break;
      }
      thread_sleep_for(BUTTON_CHECK_TIMESKIP);
    }
    return ButtonPressed::Second;
  } else if (thirdButton == 0) {
    buttonLastClicked = get_ms_count();
    thread_sleep_for(BUTTON_PRESSED_THREADSLEEP);
    while (true) {
      if (thirdButton == 1) {
        break;
      }
      thread_sleep_for(BUTTON_CHECK_TIMESKIP);
    }
    return ButtonPressed::Third;
  } else if (fourthButton == 0) {
    buttonLastClicked = get_ms_count();
    thread_sleep_for(BUTTON_PRESSED_THREADSLEEP);
    while (true) {
      if (fourthButton == 1) {
        break;
      }
      thread_sleep_for(BUTTON_CHECK_TIMESKIP);
    }
    return ButtonPressed::Fourth;
  } else
    return ButtonPressed::NoButtonPressed;
}

// Включает реле и уведомляет светодиодом об успехе;
// Очищает память.
void tryOpenLockSuccess() {
  printf("door is open!\n");
  lockIsOpen = true;
  buttonLastClicked = TIMESTAMP_NONE;
  relay = 1; // включаем питание на реле
  for (int i = 0; i < 10000; i += 1000) { // десять секунд мигаем светодиодом
    led = 1;
    thread_sleep_for(DEFAULT_THREADSLEEP * 5);
    led = 0;
    thread_sleep_for(DEFAULT_THREADSLEEP * 5);
  }
  relay = 0;
  lockIsOpen = false;
  currentButtonsPressed.clear();
  printf("door is closed!\n");
}

// Уведомляет светодиодом о неудаче;
// Очищает память.
void tryOpenLockFailure() {
  printf("invalid attempt to open the lock.\n");
  lockIsOpen = false;
  for (int i = 0; i < 3; i++) {
    led = 1;
    thread_sleep_for(DEFAULT_THREADSLEEP);
    led = 0;
    thread_sleep_for(DEFAULT_THREADSLEEP);
  }
  currentButtonsPressed.clear();
}

// Проверяет, была ли нажата любая клавиша
// в течение некоторого времени.
bool checkNoButtonPressedInMs(uint64_t ms) {
  if (lockIsOpen || buttonLastClicked == TIMESTAMP_NONE)
    return false;

  uint64_t current_ticks = get_ms_count();
  uint64_t diff = current_ticks - buttonLastClicked;
  if (diff >= ms) {
    buttonLastClicked = TIMESTAMP_NONE;
    return true;
  }

  return false;
}

void loop_handler() {
  led = 0;
  ButtonPressed currentButton = isButtonPressed();
  if (checkNoButtonPressedInMs(BUTTONS_INACTIVE_TRIGGER * 1000)) {
    printf("No button pressed in %d seconds, memory reset...\n",
           BUTTONS_INACTIVE_TRIGGER);
    tryOpenLockFailure();
  } else if (currentButton != ButtonPressed::NoButtonPressed) {
    currentButtonsPressed.push_back(currentButton);
    printf("%d buttons pressed now:\n", currentButtonsPressed.size());
    printVector(currentButtonsPressed);
    printf("right sequence:\n");
    printVector(rightButtonsSequence);
    if (currentButtonsPressed.size() >= SEQUENCE_LENGTH) {
      printf("comparing sequences...\n");
      if (std::equal(rightButtonsSequence.begin(), rightButtonsSequence.end(),
                     currentButtonsPressed.begin())) {
        tryOpenLockSuccess();
      } else {
        tryOpenLockFailure();
      }
    } else {
      led = 1;
      printf("Button %" PRId32 " pressed\n", static_cast<int>(currentButton));
    }
  }
}

void initialize() {
  printf("initializing the environment...\n");
  led = 0;   // светодиод выключен
  relay = 0; // реле выключено
  init_buttons();
  buttonLastClicked = TIMESTAMP_NONE; // клавиша еще не была нажата
  lockIsOpen = false;
  setupLock((const ButtonPressed[]){ButtonPressed::Fourth, ButtonPressed::First,
                                    ButtonPressed::Second,
                                    ButtonPressed::Third},
            SEQUENCE_LENGTH);
}

void create_loop(void (*event_handler)(void)) {
  while (true)
    event_handler();
}

int main() {
  initialize();
  create_loop(loop_handler);
}
