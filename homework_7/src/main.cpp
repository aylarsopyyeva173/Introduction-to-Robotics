#include <cstdint>
#include <cstdlib>

#include "driver/gpio.h"
#include "driver/i2c.h"
#include "driver/ledc.h"
#include "esp_err.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "esp_adc/adc_oneshot.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// =====================================================
// LCD PINS - ORIGINAL WORKING CONFIGURATION
// =====================================================

constexpr gpio_num_t LCD_RS = GPIO_NUM_23;
constexpr gpio_num_t LCD_E = GPIO_NUM_22;

constexpr gpio_num_t LCD_DATA[4] = {
    GPIO_NUM_21, // D4
    GPIO_NUM_19, // D5
    GPIO_NUM_18, // D6
    GPIO_NUM_17  // D7
};

// Joystick
constexpr gpio_num_t JOY_SW = GPIO_NUM_32;

// HC-SR04
constexpr gpio_num_t TRIG_PIN = GPIO_NUM_25;
constexpr gpio_num_t ECHO_PIN = GPIO_NUM_26;

// MPU6050
constexpr gpio_num_t I2C_SDA = GPIO_NUM_4;
constexpr gpio_num_t I2C_SCL = GPIO_NUM_5;
constexpr uint8_t MPU_ADDRESS = 0x68;

// Buzzer
constexpr gpio_num_t BUZZER_PIN = GPIO_NUM_13;

// =====================================================
// TIME
// =====================================================

int64_t millisNow()
{
    return esp_timer_get_time() / 1000;
}

// =====================================================
// LCD DRIVER - PRESERVED FROM YOUR WORKING CODE
// IMPORTANT: lcdSetCursor(column, row)
// =====================================================

void lcdWriteNibble(uint8_t value)
{
    for (int i = 0; i < 4; i++) {
        gpio_set_level(
            LCD_DATA[i],
            (value >> i) & 1
        );
    }

    esp_rom_delay_us(1);
    gpio_set_level(LCD_E, 1);
    esp_rom_delay_us(2);
    gpio_set_level(LCD_E, 0);
    esp_rom_delay_us(1);
}

void lcdWriteByte(uint8_t value, bool data)
{
    gpio_set_level(LCD_RS, data ? 1 : 0);

    lcdWriteNibble(value >> 4);
    lcdWriteNibble(value & 0x0F);

    esp_rom_delay_us(50);
}

void lcdCommand(uint8_t command)
{
    lcdWriteByte(command, false);

    if (command == 0x01 || command == 0x02) {
        esp_rom_delay_us(2000);
    }
}

void lcdData(uint8_t value)
{
    lcdWriteByte(value, true);
}

void lcdSetCursor(uint8_t column, uint8_t row)
{
    if (column >= 16 || row >= 2) {
        return;
    }

    lcdCommand((row == 0 ? 0x80 : 0xC0) + column);
}

void lcdPrint(const char* text)
{
    while (*text) {
        lcdData(static_cast<uint8_t>(*text++));
    }
}

void lcdClear()
{
    lcdCommand(0x01);
}

void lcdCreateChar(uint8_t location, const uint8_t charmap[])
{
    location &= 0x07;

    lcdCommand(0x40 | (location << 3));

    for (int i = 0; i < 8; i++) {
        lcdData(charmap[i]);
    }
}

void configureLcd()
{
    gpio_config_t config = {};

    config.pin_bit_mask =
        (1ULL << LCD_RS) |
        (1ULL << LCD_E);

    for (gpio_num_t pin : LCD_DATA) {
        config.pin_bit_mask |= (1ULL << pin);
    }

    config.mode = GPIO_MODE_OUTPUT;

    ESP_ERROR_CHECK(gpio_config(&config));

    gpio_set_level(LCD_RS, 0);
    gpio_set_level(LCD_E, 0);

    vTaskDelay(pdMS_TO_TICKS(50));

    // Original initialization sequence
    lcdWriteNibble(0x03);
    esp_rom_delay_us(5000);

    lcdWriteNibble(0x03);
    esp_rom_delay_us(5000);

    lcdWriteNibble(0x03);
    esp_rom_delay_us(200);

    lcdWriteNibble(0x02);

    lcdCommand(0x28); // 4-bit, 2 lines
    lcdCommand(0x08); // Display OFF
    lcdCommand(0x01); // Clear
    lcdCommand(0x06); // Entry mode
    lcdCommand(0x0C); // Display ON
}

// =====================================================
// CUSTOM CHARACTERS
// =====================================================

void createCharacters()
{
    const uint8_t player[8] = {
        0b00100,
        0b01110,
        0b11111,
        0b10101,
        0b11111,
        0b01110,
        0b01010,
        0b00000
    };

    const uint8_t asteroid1[8] = {
        0b00100,
        0b01110,
        0b11111,
        0b11011,
        0b11111,
        0b01110,
        0b00100,
        0b00000
    };

    const uint8_t asteroid2[8] = {
        0b00000,
        0b01110,
        0b10101,
        0b11111,
        0b10101,
        0b01110,
        0b00000,
        0b00000
    };

    const uint8_t shield[8] = {
        0b01110,
        0b11111,
        0b11011,
        0b11011,
        0b11011,
        0b11111,
        0b01110,
        0b00000
    };

    lcdCreateChar(0, player);
    lcdCreateChar(1, asteroid1);
    lcdCreateChar(2, asteroid2);
    lcdCreateChar(3, shield);
}

// =====================================================
// GAME VARIABLES
// =====================================================

enum GameState {
    START_SCREEN,
    PLAYING,
    GAME_OVER
};

GameState gameState = START_SCREEN;

constexpr int PLAYER_COL = 4;
constexpr int INITIAL_LIVES = 3;

int playerRow = 0;
int asteroidRow = 1;
int asteroidCol = 15;

int score = 0;
int lives = INITIAL_LIVES;

bool shieldActive = false;
bool asteroidFrame = false;

int64_t shieldUntil = 0;
int64_t lastShieldTime = 0;
int64_t lastAsteroidMove = 0;
int64_t lastJoystickMove = 0;
int64_t lastMpuRead = 0;
int64_t lastAnimation = 0;
int64_t lastLcdUpdate = 0;

bool mpuReady = false;

// =====================================================
// JOYSTICK
// =====================================================

adc_oneshot_unit_handle_t adcHandle;

void initJoystick()
{
    adc_oneshot_unit_init_cfg_t unitConfig = {};
    unitConfig.unit_id = ADC_UNIT_1;

    ESP_ERROR_CHECK(
        adc_oneshot_new_unit(&unitConfig, &adcHandle)
    );

    adc_oneshot_chan_cfg_t channelConfig = {};
    channelConfig.bitwidth = ADC_BITWIDTH_12;
    channelConfig.atten = ADC_ATTEN_DB_12;

    ESP_ERROR_CHECK(
        adc_oneshot_config_channel(
            adcHandle, ADC_CHANNEL_6, &channelConfig
        )
    );

    ESP_ERROR_CHECK(
        adc_oneshot_config_channel(
            adcHandle, ADC_CHANNEL_7, &channelConfig
        )
    );

    gpio_config_t buttonConfig = {};
    buttonConfig.pin_bit_mask = (1ULL << JOY_SW);
    buttonConfig.mode = GPIO_MODE_INPUT;
    buttonConfig.pull_up_en = GPIO_PULLUP_ENABLE;
    buttonConfig.pull_down_en = GPIO_PULLDOWN_DISABLE;
    buttonConfig.intr_type = GPIO_INTR_DISABLE;

    ESP_ERROR_CHECK(gpio_config(&buttonConfig));
}

void readJoystick()
{
    int x = 0;
    int y = 0;

    adc_oneshot_read(adcHandle, ADC_CHANNEL_6, &x);
    adc_oneshot_read(adcHandle, ADC_CHANNEL_7, &y);

    const int64_t now = millisNow();

    if (now - lastJoystickMove < 180) {
        return;
    }

    if (y < 1000 && playerRow == 0) {
        playerRow = 1;
        lastJoystickMove = now;
    }
    else if (y > 3000 && playerRow == 1) {
        playerRow = 0;
        lastJoystickMove = now;
    }
}

// =====================================================
// BUZZER - NON-BLOCKING SOUND EFFECTS
// =====================================================

enum SoundType {
    SOUND_NONE,
    SOUND_COLLISION,
    SOUND_POINT,
    SOUND_SHIELD
};

SoundType currentSound = SOUND_NONE;
int soundPhase = 0;
int64_t soundDeadline = 0;

void initBuzzer()
{
    ledc_timer_config_t timer = {};

    timer.speed_mode = LEDC_LOW_SPEED_MODE;
    timer.duty_resolution = LEDC_TIMER_10_BIT;
    timer.timer_num = LEDC_TIMER_0;
    timer.freq_hz = 2000;
    timer.clk_cfg = LEDC_AUTO_CLK;

    ESP_ERROR_CHECK(ledc_timer_config(&timer));

    ledc_channel_config_t channel = {};

    channel.gpio_num = BUZZER_PIN;
    channel.speed_mode = LEDC_LOW_SPEED_MODE;
    channel.channel = LEDC_CHANNEL_0;
    channel.timer_sel = LEDC_TIMER_0;
    channel.duty = 0;
    channel.hpoint = 0;

    ESP_ERROR_CHECK(ledc_channel_config(&channel));
}

void buzzerOn(int frequency)
{
    ledc_set_freq(
        LEDC_LOW_SPEED_MODE,
        LEDC_TIMER_0,
        frequency
    );

    ledc_set_duty(
        LEDC_LOW_SPEED_MODE,
        LEDC_CHANNEL_0,
        512
    );

    ledc_update_duty(
        LEDC_LOW_SPEED_MODE,
        LEDC_CHANNEL_0
    );
}

void buzzerOff()
{
    ledc_set_duty(
        LEDC_LOW_SPEED_MODE,
        LEDC_CHANNEL_0,
        0
    );

    ledc_update_duty(
        LEDC_LOW_SPEED_MODE,
        LEDC_CHANNEL_0
    );
}

void startSound(SoundType sound)
{
    currentSound = sound;
    soundPhase = 0;

    const int64_t now = millisNow();

    if (sound == SOUND_COLLISION) {
        buzzerOn(250);
        soundDeadline = now + 100;
    }
    else if (sound == SOUND_POINT) {
        buzzerOn(1200);
        soundDeadline = now + 70;
    }
    else if (sound == SOUND_SHIELD) {
        buzzerOn(900);
        soundDeadline = now + 100;
    }
}

void updateBuzzer()
{
    if (currentSound == SOUND_NONE) {
        return;
    }

    const int64_t now = millisNow();

    if (now < soundDeadline) {
        return;
    }

    if (currentSound == SOUND_COLLISION) {
        if (soundPhase == 0) {
            buzzerOn(150);
            soundPhase = 1;
            soundDeadline = now + 100;
        }
        else {
            buzzerOff();
            currentSound = SOUND_NONE;
        }
    }
    else if (currentSound == SOUND_POINT) {
        if (soundPhase == 0) {
            buzzerOn(1800);
            soundPhase = 1;
            soundDeadline = now + 70;
        }
        else {
            buzzerOff();
            currentSound = SOUND_NONE;
        }
    }
    else {
        buzzerOff();
        currentSound = SOUND_NONE;
    }
}

// =====================================================
// HC-SR04
// =====================================================

enum EchoState {
    ECHO_IDLE,
    ECHO_WAIT_RISE,
    ECHO_WAIT_FALL
};

EchoState echoState = ECHO_IDLE;

int distanceCm = -1;

int64_t echoStartTime = 0;
int64_t echoRiseTime = 0;
int64_t lastUltrasonicTrigger = 0;

void initUltrasonic()
{
    gpio_config_t trigConfig = {};
    trigConfig.pin_bit_mask = (1ULL << TRIG_PIN);
    trigConfig.mode = GPIO_MODE_OUTPUT;

    ESP_ERROR_CHECK(gpio_config(&trigConfig));

    gpio_config_t echoConfig = {};
    echoConfig.pin_bit_mask = (1ULL << ECHO_PIN);
    echoConfig.mode = GPIO_MODE_INPUT;

    ESP_ERROR_CHECK(gpio_config(&echoConfig));

    gpio_set_level(TRIG_PIN, 0);
}

void updateUltrasonic()
{
    const int64_t now = esp_timer_get_time();

    if (echoState == ECHO_IDLE) {

        if (now - lastUltrasonicTrigger >= 60000) {

            gpio_set_level(TRIG_PIN, 0);
            esp_rom_delay_us(2);

            gpio_set_level(TRIG_PIN, 1);
            esp_rom_delay_us(10);
            gpio_set_level(TRIG_PIN, 0);

            echoStartTime = now;
            lastUltrasonicTrigger = now;

            echoState = ECHO_WAIT_RISE;
        }
    }
    else if (echoState == ECHO_WAIT_RISE) {

        if (gpio_get_level(ECHO_PIN)) {
            echoRiseTime = esp_timer_get_time();
            echoState = ECHO_WAIT_FALL;
        }
        else if (now - echoStartTime > 30000) {
            distanceCm = -1;
            echoState = ECHO_IDLE;
        }
    }
    else if (echoState == ECHO_WAIT_FALL) {

        if (!gpio_get_level(ECHO_PIN)) {

            const int64_t duration =
                esp_timer_get_time() - echoRiseTime;

            distanceCm = static_cast<int>(duration / 58);

            echoState = ECHO_IDLE;
        }
        else if (now - echoRiseTime > 30000) {
            distanceCm = -1;
            echoState = ECHO_IDLE;
        }
    }
}

void updateShield()
{
    const int64_t now = millisNow();

    if (distanceCm > 0 &&
        distanceCm <= 20 &&
        now - lastShieldTime >= 3500 &&
        !shieldActive) {

        shieldActive = true;
        shieldUntil = now + 1800;
        lastShieldTime = now;

        startSound(SOUND_SHIELD);
    }

    if (shieldActive && now >= shieldUntil) {
        shieldActive = false;
    }
}

// =====================================================
// MPU6050
// =====================================================

esp_err_t mpuWrite(uint8_t reg, uint8_t value)
{
    uint8_t data[2] = {reg, value};

    return i2c_master_write_to_device(
        I2C_NUM_0,
        MPU_ADDRESS,
        data,
        sizeof(data),
        pdMS_TO_TICKS(100)
    );
}

esp_err_t mpuRead(
    uint8_t reg,
    uint8_t* data,
    size_t length
)
{
    return i2c_master_write_read_device(
        I2C_NUM_0,
        MPU_ADDRESS,
        &reg,
        1,
        data,
        length,
        pdMS_TO_TICKS(100)
    );
}

void initMPU6050()
{
    i2c_config_t config = {};

    config.mode = I2C_MODE_MASTER;
    config.sda_io_num = I2C_SDA;
    config.scl_io_num = I2C_SCL;
    config.sda_pullup_en = GPIO_PULLUP_ENABLE;
    config.scl_pullup_en = GPIO_PULLUP_ENABLE;
    config.master.clk_speed = 100000;

    esp_err_t result =
        i2c_param_config(I2C_NUM_0, &config);

    if (result != ESP_OK) {
        mpuReady = false;
        return;
    }

    result = i2c_driver_install(
        I2C_NUM_0,
        I2C_MODE_MASTER,
        0,
        0,
        0
    );

    if (result != ESP_OK &&
        result != ESP_ERR_INVALID_STATE) {
        mpuReady = false;
        return;
    }

    // Wake up MPU6050
    result = mpuWrite(0x6B, 0x00);

    mpuReady = (result == ESP_OK);
}

void updateMPU()
{
    if (!mpuReady) {
        return;
    }

    const int64_t now = millisNow();

    if (now - lastMpuRead < 100) {
        return;
    }

    lastMpuRead = now;

    uint8_t data[6] = {};

    if (mpuRead(0x3B, data, 6) != ESP_OK) {
        return;
    }

    const int16_t accelX = static_cast<int16_t>(
        (static_cast<uint16_t>(data[0]) << 8) |
        data[1]
    );

    static int64_t lastTiltMove = 0;

    if (now - lastTiltMove < 500) {
        return;
    }

    if (accelX > 6500) {
        playerRow = 1;
        lastTiltMove = now;
    }
    else if (accelX < -6500) {
        playerRow = 0;
        lastTiltMove = now;
    }
}

// =====================================================
// ADAPTIVE GAME SPEED
// =====================================================

int getGameSpeed()
{
    int speed = 300 - (score / 5) * 25;

    if (speed < 120) {
        speed = 120;
    }

    return speed;
}

// =====================================================
// GAME SCREENS
// =====================================================

void drawStartScreen()
{
    lcdClear();

    lcdSetCursor(0, 0);
    lcdPrint(" SENSOR ARCADE  ");

    lcdSetCursor(0, 1);
    lcdPrint("Press SW to play");
}

void drawGameOver()
{
    lcdClear();

    lcdSetCursor(0, 0);
    lcdPrint("   GAME OVER    ");

    lcdSetCursor(0, 1);
    lcdPrint("Score: ");

    int value = score;

    if (value < 0) value = 0;
    if (value > 9999) value = 9999;

    char digits[5];
    int count = 0;

    do {
        digits[count++] = '0' + (value % 10);
        value /= 10;
    } while (value > 0 && count < 4);

    for (int i = count - 1; i >= 0; i--) {
        lcdData(digits[i]);
    }

    lcdPrint(" SW=Restart");
}

// =====================================================
// GAME DISPLAY
// =====================================================

void drawGame()
{
    // Clear only the game area
    for (int row = 0; row < 2; row++) {
        lcdSetCursor(4, row);

        for (int col = 4; col < 16; col++) {
            lcdData(' ');
        }
    }

    int displayScore = score % 100;

    if (displayScore < 0) displayScore = 0;

    int displayLives = lives;

    if (displayLives < 0) displayLives = 0;
    if (displayLives > 9) displayLives = 9;

    char status[5];

    status[0] = '0' + displayScore / 10;
    status[1] = '0' + displayScore % 10;
    status[2] = '0' + displayLives;
    status[3] = ' ';
    status[4] = '\0';

    lcdSetCursor(0, 0);
    lcdPrint(status);

    // Player
    lcdSetCursor(PLAYER_COL, playerRow);
    lcdData(shieldActive ? 3 : 0);

    // Asteroid
    if (asteroidCol >= PLAYER_COL &&
        asteroidCol <= 15) {

        lcdSetCursor(asteroidCol, asteroidRow);
        lcdData(asteroidFrame ? 1 : 2);
    }
}

// =====================================================
// GAME RESET
// =====================================================

void resetGame()
{
    score = 0;
    lives = INITIAL_LIVES;

    playerRow = 0;
    asteroidCol = 15;
    asteroidRow = rand() % 2;

    shieldActive = false;

    lastAsteroidMove = millisNow();
    lastAnimation = millisNow();
    lastLcdUpdate = 0;

    gameState = PLAYING;

    lcdClear();
}

// =====================================================
// ASTEROID AND COLLISION
// =====================================================

void updateAsteroid()
{
    const int64_t now = millisNow();

    if (now - lastAsteroidMove < getGameSpeed()) {
        return;
    }

    lastAsteroidMove = now;

    asteroidCol--;

    if (asteroidCol == PLAYER_COL &&
        asteroidRow == playerRow) {

        if (shieldActive) {
            shieldActive = false;
        }
        else {
            lives--;
            startSound(SOUND_COLLISION);
        }
    }

    if (asteroidCol < PLAYER_COL) {
        score++;

        startSound(SOUND_POINT);

        asteroidCol = 15;
        asteroidRow = rand() % 2;
    }

    if (lives <= 0) {
        gameState = GAME_OVER;
        drawGameOver();
    }
}

// =====================================================
// ANIMATION
// =====================================================

void updateAnimation()
{
    const int64_t now = millisNow();

    if (now - lastAnimation >= 250) {
        asteroidFrame = !asteroidFrame;
        lastAnimation = now;
    }
}

// =====================================================
// BUTTON
// =====================================================

void handleButton()
{
    static bool previousState = true;
    static int64_t lastPress = 0;

    const bool currentState = gpio_get_level(JOY_SW);
    const int64_t now = millisNow();

    if (previousState &&
        !currentState &&
        now - lastPress > 300) {

        lastPress = now;

        if (gameState == START_SCREEN) {
            resetGame();
        }
        else if (gameState == GAME_OVER) {
            gameState = START_SCREEN;
            drawStartScreen();
        }
    }

    previousState = currentState;
}

// =====================================================
// MAIN APPLICATION
// =====================================================

extern "C" void app_main(void)
{
    configureLcd();
    createCharacters();

    initJoystick();
    initBuzzer();
    initUltrasonic();
    initMPU6050();

    srand(static_cast<unsigned int>(esp_timer_get_time()));

    drawStartScreen();

    while (true) {

        handleButton();

        // Sound updates independently of game logic
        updateBuzzer();

        if (gameState == PLAYING) {

            readJoystick();

            updateUltrasonic();
            updateShield();

            updateMPU();

            updateAsteroid();
            updateAnimation();

            const int64_t now = millisNow();

            if (now - lastLcdUpdate >= 100) {
                drawGame();
                lastLcdUpdate = now;
            }
        }

        vTaskDelay(pdMS_TO_TICKS(2));
    }
}
