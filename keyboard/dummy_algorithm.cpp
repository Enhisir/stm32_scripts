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
#define KEBOARD_SIZE 4
#define BUTTON_PRESSED_THREADSLEEP 125
#define BUTTON_CHECK_TIMESKIP 10
#define BUTTONS_INACTIVE_TRIGGER 5
#define DEFAULT_THREADSLEEP 100
#define TIMESTAMP_NONE -1

enum class ButtonPressed {
  NoButtonPressed = -1,
  First = 0,
  Second = 1,
  Third = 2,
  Fourth = 3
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

void printButtons(const vector<ButtonPressed> &buttons) {
  printf("[");
  for (size_t i = 0; i < buttons.size(); i++) {
    printf("%d", static_cast<int>(buttons[i]) + 1);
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

std::vector<bool> keyboardState(4);

bool checkButtonPressedNow(int button_index) {
    switch (button_index) {
        case 0: return firstButton == 0;
        case 1: return secondButton == 0;
        case 2: return thirdButton == 0;
        case 3: return fourthButton == 0;
        default: return false;
    }
}

ButtonPressed getButtonPressed() {
    for (int button_index = 0; button_index < KEBOARD_SIZE; button_index++) {
        bool isPressedNow = checkButtonPressedNow(button_index);
        if (!isPressedNow) {
            keyboardState[button_index] = false;
            continue;
        }
        if (isPressedNow && keyboardState[button_index] == false) {
            led = 1;
            thread_sleep_for(BUTTON_PRESSED_THREADSLEEP);
            buttonLastClicked = get_ms_count();
            keyboardState[button_index] = true;
            led = 0;
            return static_cast<ButtonPressed>(button_index);
        }
    }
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

void print_sequences() {
    printf("%d buttons pressed now: ", currentButtonsPressed.size());
    printButtons(currentButtonsPressed);
    printf("right sequence: ");
    printButtons(rightButtonsSequence);
}

void loop_handler() {
  ButtonPressed currentButton = getButtonPressed();
  if (checkNoButtonPressedInMs(BUTTONS_INACTIVE_TRIGGER * 1000)) {
    printf("No button pressed in %d seconds, memory reset...\n",
           BUTTONS_INACTIVE_TRIGGER);
    tryOpenLockFailure();
    return;
  } 
  
  
  if (currentButton != ButtonPressed::NoButtonPressed) {
    currentButtonsPressed.push_back(currentButton);
    printf("Button %" PRId32 " pressed\n", static_cast<int>(currentButton) + 1);
    print_sequences();
    if (currentButtonsPressed.size() >= SEQUENCE_LENGTH) {
      printf("comparing sequences...\n");
      if (std::equal(rightButtonsSequence.begin(), rightButtonsSequence.end(),
                     currentButtonsPressed.begin())) {
        tryOpenLockSuccess();
      } else {
        tryOpenLockFailure();
      }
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
