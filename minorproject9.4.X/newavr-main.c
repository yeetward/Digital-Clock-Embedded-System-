#include <xc.h>
#include <avr/interrupt.h>
#include <stdint.h>
#include <avr/eeprom.h>
#define HOUR_EEPROM_ADDR    ((uint8_t *)0)
#define MINUTE_EEPROM_ADDR  ((uint8_t *)1) 
#define SECOND_EEPROM_ADDR  ((uint8_t *)2)
#define AMPM_EEPROM_ADDR    ((uint8_t *)3)
#define FORMAT_EEPROM_ADDR  ((uint8_t *)4)  // 0=12-hour, 1=24-hour
int hour = 1, minutes = 0, seconds = 0, am_pm = 0;
int twenty_four = 0;

volatile unsigned long millis = 0;
int colon_state = 0;


void wait_ms(unsigned long ms) {
    unsigned long start = millis;
    while ((millis - start) < ms);
}
void setup() {
    // === I/O Setup ===
    DDRD = 0b00001000;    // Set PD3 as output
    PORTD = 0b00000000;

    DDRB = 0b00000101;    // Set PB0, PB2 as outputs
    PORTB = 0b00000000;

    DDRC &= 0b11110001;   // Set A1, A2, A3 as inputs
    PORTC |= 0b00001110;  // Enable pull-ups for A1, A2, A3

    // Timer0: 1ms interrupt (for millis)
    TCCR0A = (1 << WGM01);                     // CTC mode
    TCCR0B = (1 << CS01) | (1 << CS00);        // Prescaler 64
    OCR0A = 249;                               // 1ms period
    TIMSK0 = (1 << OCIE0A);                    // Enable COMPA interrupt
    TCNT0 = 0;

    // Timer1: 500ms interrupt (for colon_state)
    TCCR1A = 0;                                // CTC mode
    TCCR1B = (1 << WGM12) | (1 << CS12);       // Prescaler 256
    OCR1A = 31248;                             // 500ms period
    TIMSK1 = (1 << OCIE1A);                    // Enable COMPA interrupt
    TCNT1 = 0;

    sei(); // Enable global interrupts
}

void setupADC() {
    DDRC &= ~(1 << PC0);     // ADC0 as input
    DIDR0 |= (1 << ADC0D);   // Disable digital input on PC0
    ADMUX = (1 << REFS0);    // AVcc reference, ADC0
    ADCSRA = (1 << ADEN) | (1 << ADPS1) | (1 << ADPS0); // Enable ADC, prescaler 8
}

uint16_t readAtoD() {
    ADCSRA |= (1 << ADSC);            // Start conversion
    while (ADCSRA & (1 << ADSC));     // Wait for conversion to finish
    return ADC;
}



ISR(TIMER0_COMPA_vect) {
    // This ISR runs every ~1.024ms with 16MHz and prescaler 64
    millis++;
}

ISR(TIMER1_COMPA_vect) {
    // This ISR runs every 500 ms (based on Timer1 setup with prescaler 1024)
      // Increment seconds counter
    colon_state = !colon_state;
}

void sendData(uint8_t segments, uint8_t digits) {
    PORTB &= 0b11111011;  // Clear PB2 (Clock Latch)
    // Send segment bits
    for (int i = 0; i < 8; i++) {
        PORTB &= 0b11111110; // Clear PB0
        if (segments & 0b10000000) {
            PORTD |= 0b00001000;
        } else {
            PORTD &= 0b11110111;
        }
        PORTB |= 0b00000001; // Clock pulse
        segments <<= 1;
    }
    // Send digit bits
    for (int i = 0; i < 8; i++) {
        PORTB &= 0b11111110; // Clear PB0
        if (digits & 0b10000000) {
            PORTD |= 0b00001000;
        } else {
            PORTD &= 0b11110111;
        }
        PORTB |= 0b00000001; // Clock pulse
        digits <<= 1;
    }
    PORTB |= 0b00000100; // Latch data
}

const uint8_t SEGMENT_MAP[] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66,
    0x6D, 0x7D, 0x07, 0x7F, 0x6F,  // 0-9
    0x77, 0x7C, 0x39, 0x5E, 0x79, 0x71, // A-F
    0x00, 0x40 // Blank and custom
};

uint8_t segmentMap(uint8_t value) {
    return SEGMENT_MAP[value];
}
void saveClockStateToEEPROM() {
    eeprom_update_byte(HOUR_EEPROM_ADDR, hour);
    eeprom_update_byte(MINUTE_EEPROM_ADDR, minutes);
    eeprom_update_byte(SECOND_EEPROM_ADDR, seconds);
    eeprom_update_byte(AMPM_EEPROM_ADDR, am_pm);
    eeprom_update_byte(FORMAT_EEPROM_ADDR, twenty_four);
}

void loadClockStateFromEEPROM() {
    hour = eeprom_read_byte(HOUR_EEPROM_ADDR);
    minutes = eeprom_read_byte(MINUTE_EEPROM_ADDR);
    seconds = eeprom_read_byte(SECOND_EEPROM_ADDR);
    am_pm = eeprom_read_byte(AMPM_EEPROM_ADDR);
    twenty_four = eeprom_read_byte(FORMAT_EEPROM_ADDR);
    
    // Initialize defaults if EEPROM is empty (0xFF)
    if(hour == 0xFF) {
        hour = 12;
        minutes = 0;
        seconds = 0;
        am_pm = 0;       // AM
        twenty_four = 0; // 12-hour mode
        saveClockStateToEEPROM();
    }
}







enum STATE { STATE_0, STATE_1 , STATE_2 };
enum STATE current_stateSA1 = STATE_0;
enum STATE current_stateSA3 = STATE_0;

int main(void) {
    setup();    
    setupADC();
    
    loadClockStateFromEEPROM();
    setupADC();
    
    int left_digit_hour, right_digit_hour;
    int left_digit_minutes, right_digit_minutes;
    int left_digit_seconds, right_digit_seconds;
    
   
    
    while (1) {
        left_digit_hour = hour / 10;   
        right_digit_hour = hour % 10; 
        left_digit_minutes = minutes / 10;
        right_digit_minutes = minutes % 10;
        left_digit_seconds = seconds / 10;
        right_digit_seconds = seconds % 10;
        

        switch (current_stateSA3) {
            case STATE_0:
                switch (current_stateSA1) {
                    case STATE_0:;
                        unsigned long start_time = millis;
                        unsigned long duration = (readAtoD() * 990.0 / 1023.0) + 10; // Maps 0-1023 to 10-1000ms

                        while (millis - start_time < duration) {
                            // Display hours - different handling for 12/24 hour modes
                            if (twenty_four) {
                                // 24-hour format - always show leading zero
                                sendData(segmentMap(left_digit_hour), ~(1 << 0) & 0x1F);  // Left digit (even if 0)
                                wait_ms(1);
                                sendData(segmentMap(right_digit_hour), ~(1 << 1) & 0x1F); // Right digit
                                wait_ms(1);
                                sendData(0x00, ~(1 << 4) & 0x1F);  // Blank AM/PM in 24-hour mode
                                wait_ms(1);
                            } else {
                                // 12-hour format - original behavior
                                if (hour >= 10) {
                                    sendData(segmentMap(left_digit_hour), ~(1 << 0) & 0x1F);
                                    wait_ms(1);
                                    sendData(segmentMap(right_digit_hour), ~(1 << 1) & 0x1F);
                                    wait_ms(1);
                                } else {
                                    sendData(segmentMap(right_digit_hour), ~(1 << 1) & 0x1F);
                                    wait_ms(1);
                                    sendData(0x00, ~(1 << 0) & 0x1F);  // Blank leading zero
                                    wait_ms(1);
                                }

                                // AM/PM indicator only in 12-hour mode
                                if (am_pm == 1) {
                                    sendData(segmentMap(11), ~(1 << 4) & 0x1F);  // 'P' for PM
                                    wait_ms(1);
                                } else {
                                    sendData(0x00, ~(1 << 4) & 0x1F);  // Blank for AM
                                    wait_ms(1);
                                }
                            }

                            sendData(segmentMap(left_digit_minutes), ~(1 << 2) & 0x1F);
                            wait_ms(1);
                            sendData(segmentMap(right_digit_minutes), ~(1 << 3) & 0x1F);
                            wait_ms(1);

                            if (colon_state == 1) {
                                sendData(segmentMap(2), (~(1 << 4) & 0x1F));  // Colon ON
                            } else {
                                sendData(0x00, (~(1 << 4) & 0x1F));  // Colon OFF
                            }
                            wait_ms(1);
                            

                            // A1: Toggle 12/24 hour format after 2s hold, go to STATE_1 on short press
                if ((PINC & 0b00000010) == 0) {
                    wait_ms(50); // Debounce
                    unsigned long press_start = millis;
                    unsigned long last_toggle_time = 0;
                    int initial_press = 1;

                    while ((PINC & 0b00000010) == 0) {
                        // Continue normal time display while holding button
                        left_digit_hour = hour / 10;
                        right_digit_hour = hour % 10;

                        // Display hours based on current mode
                        if (twenty_four) {
                            // 24-hour format
                            sendData(segmentMap(left_digit_hour), ~(1 << 0) & 0x1F);
                            wait_ms(1);
                            sendData(segmentMap(right_digit_hour), ~(1 << 1) & 0x1F);
                            wait_ms(1);
                            sendData(0x00, ~(1 << 4) & 0x1F); // Blank AM/PM in 24h mode
                            wait_ms(1);
                        } else {
                            // 12-hour format
                            if (hour >= 10) {
                                sendData(segmentMap(left_digit_hour), ~(1 << 0) & 0x1F);
                                wait_ms(1);
                            } else {
                                sendData(0x00, ~(1 << 0) & 0x1F); // Blank leading zero
                                wait_ms(1);
                            }
                            sendData(segmentMap(right_digit_hour), ~(1 << 1) & 0x1F);
                            wait_ms(1);
                            sendData(am_pm ? segmentMap(11) : 0x00, ~(1 << 4) & 0x1F); // AM/PM
                            wait_ms(1);
                        }

                        // Check if 2 seconds have passed since press started
                        unsigned long current_hold_time = millis - press_start;

                        // Toggle format after 2 seconds and every 2 seconds thereafter
                        if (current_hold_time >= 2000 && 
                            (current_hold_time - last_toggle_time) >= 2000) {

                            // Toggle the format
                            twenty_four = !twenty_four;

                            // Convert time between formats
                            if (twenty_four) {
                                // 12h -> 24h
                                if (am_pm) {
                                    hour = (hour == 12) ? 12 : hour + 12;
                                } else {
                                    hour = (hour == 12) ? 0 : hour;
                                }
                                am_pm = 0; // No AM/PM in 24h mode
                            } else {
                                // 24h -> 12h
                                if (hour >= 12) {
                                    hour = (hour == 12) ? 12 : hour - 12;
                                    am_pm = 1; // PM
                                } else {
                                    hour = (hour == 0) ? 12 : hour;
                                    am_pm = 0; // AM
                                }
                            }

                            last_toggle_time = current_hold_time;
                            initial_press = 0;

                            // Visual feedback (quick blink)
                            sendData(0x00, 0xFF); // Clear display
                            wait_ms(100);
                        }

                        wait_ms(10); // Small delay to prevent CPU overload
                    }

                    // Check for short press (only if no toggle occurred)
                    if (initial_press && (millis - press_start) < 2000) {
                        current_stateSA1 = STATE_1;
                        break;
                    }
                }

                // A3: Simple press to change to STATE_1 (no format toggle anymore)
                if ((PINC & 0b00001000) == 0) {
                    wait_ms(50);
                    while ((PINC & 0b00001000) == 0);
                    current_stateSA3 = STATE_1;
                    break;
                }
                            
                            
                        }

                        if (twenty_four) {
                        // 24-hour mode handling
                        if (seconds == 59 && minutes == 59 && hour == 23) {
                            // Midnight rollover (23:59:59 -> 00:00:00)
                            hour = 0;
                            minutes = 0;
                            seconds = 0;
                        } else if (seconds == 59 && minutes == 59) {
                            // Hour increment (XX:59:59 -> XX+1:00:00)
                            hour++;
                            minutes = 0;
                            seconds = 0;
                        } else if (seconds == 59) {
                            // Minute increment (XX:YY:59 -> XX:YY+1:00)
                            minutes++;
                            seconds = 0;
                        } else {
                            // Second increment
                            seconds++;
                        }
                    } else {
                        // 12-hour mode handling (original logic)
                        if (seconds == 59 && minutes == 59 && hour == 11) {
                            // Toggle AM/PM and reset time to 12:00:00
                            am_pm = !am_pm;  // Toggle AM/PM
                            hour = 12;
                            minutes = 0;
                            seconds = 0;
                        } else if (seconds == 59 && minutes == 59 && hour == 12) {
                            // Reset to 1:00:00 if it's 12:59:59
                            seconds = 0;
                            minutes = 0;
                            hour = 1;
                        } else if (seconds == 59 && minutes == 59) {
                            // Increment hour and reset minutes and seconds
                            hour++;
                            seconds = 0;
                            minutes = 0;
                        } else if (seconds == 59) {
                            // Increment minutes and reset seconds
                            seconds = 0;
                            minutes++;
                        } else {
                            // Increment seconds
                            seconds++;
                        }
                    }
                        saveClockStateToEEPROM();

                    case STATE_1:
                        

                       // Display hours - different handling for 12/24 hour modes
            if (twenty_four) {
                // 24-hour format - always show leading zero
                sendData(segmentMap(left_digit_hour), ~(1 << 0) & 0x1F);  // Left digit (even if 0)
                wait_ms(1);
                sendData(segmentMap(right_digit_hour), ~(1 << 1) & 0x1F); // Right digit
                wait_ms(1);
                sendData(0x00, ~(1 << 4) & 0x1F);  // Blank AM/PM in 24-hour mode
                wait_ms(1);
            } else {
                // 12-hour format - original behavior
                if (hour >= 10) {
                    sendData(segmentMap(left_digit_hour), ~(1 << 0) & 0x1F);
                    wait_ms(1);
                    sendData(segmentMap(right_digit_hour), ~(1 << 1) & 0x1F);
                    wait_ms(1);
                } else {
                    sendData(segmentMap(right_digit_hour), ~(1 << 1) & 0x1F);
                    wait_ms(1);
                    sendData(0x00, ~(1 << 0) & 0x1F);  // Blank leading zero
                    wait_ms(1);
                }

                // AM/PM indicator only in 12-hour mode
                if (am_pm == 1) {
                    sendData(segmentMap(11), ~(1 << 4) & 0x1F);  // 'P' for PM
                    wait_ms(1);
                } else {
                    sendData(0x00, ~(1 << 4) & 0x1F);  // Blank for AM
                    wait_ms(1);
                }
            }

                            if ((PINC & 0b00000100) == 0 && current_stateSA1 == STATE_1) {  // Button is pressed
                wait_ms(50);  // Debounce
                unsigned long press_duration = 0;
                int incremented = 0;

                while ((PINC & 0b00000100) == 0) {
                    wait_ms(10);
                    press_duration += 10;

                    // Update digits based on current hour
                    left_digit_hour = hour / 10;
                    right_digit_hour = hour % 10;

                    // Display logic - different for 12/24 hour modes
                    if (twenty_four) {
                        // 24-hour mode - always show leading zero
                        sendData(segmentMap(left_digit_hour), ~(1 << 0) & 0x1F);
                        wait_ms(5);
                    } else {
                        // 12-hour mode - no leading zero
                        if (hour >= 10) {
                            sendData(segmentMap(left_digit_hour), ~(1 << 0) & 0x1F);
                            wait_ms(5);
                        } else {
                            sendData(0x00, ~(1 << 0) & 0x1F);  // Clear left digit
                            wait_ms(5);
                        }
                    }

                    sendData(segmentMap(right_digit_hour), ~(1 << 1) & 0x1F);
                    wait_ms(5);

                    // AM/PM indicator only in 12-hour mode
                    if (!twenty_four) {
                        sendData(am_pm ? segmentMap(11) : 0x00, ~(1 << 4) & 0x1F);
                        wait_ms(5);
                    } else {
                        sendData(0x00, ~(1 << 4) & 0x1F);  // Blank in 24-hour mode
                        wait_ms(5);
                    }

                    // Hold logic (every 250ms)
                    if (press_duration % 250 == 0) {
                        if (twenty_four) {
                            // 24-hour mode increment (0-23)
                            hour = (hour == 23) ? 0 : hour + 1;
                        } else {
                            // 12-hour mode increment (with AM/PM toggle at 11)
                            if (hour == 12) {
                                hour = 1;
                            } else if (hour == 11) {
                                hour++;
                                am_pm = !am_pm;
                            } else {
                                hour++;
                            }
                        }
                        incremented = 1;
                        saveClockStateToEEPROM();
                    }
                }

                // Single short press
                if (press_duration < 250 && incremented == 0) {
                    if (twenty_four) {
                        // 24-hour mode increment (0-23)
                        hour = (hour == 23) ? 0 : hour + 1;
                    } else {
                        // 12-hour mode increment (with AM/PM toggle at 11)
                        if (hour == 12) {
                            hour = 1;
                        } else if (hour == 11) {
                            hour++;
                            am_pm = !am_pm;
                        } else {
                            hour++;
                        }
                    }
                }
                saveClockStateToEEPROM();

                // Final display update after increment
                left_digit_hour = hour / 10;
                right_digit_hour = hour % 10;

                if (twenty_four) {
                    // 24-hour mode - always show leading zero
                    sendData(segmentMap(left_digit_hour), ~(1 << 0) & 0x1F);
                    wait_ms(5);
                } else {
                    // 12-hour mode - no leading zero
                    if (hour >= 10) {
                        sendData(segmentMap(left_digit_hour), ~(1 << 0) & 0x1F);
                        wait_ms(5);
                    } else {
                        sendData(0x00, ~(1 << 0) & 0x1F);
                        wait_ms(5);
                    }
                }

                sendData(segmentMap(right_digit_hour), ~(1 << 1) & 0x1F);
                wait_ms(5);

                // AM/PM indicator only in 12-hour mode
                if (!twenty_four) {
                    sendData(am_pm ? segmentMap(11) : 0x00, ~(1 << 4) & 0x1F);
                    wait_ms(5);
                } else {
                    sendData(0x00, ~(1 << 4) & 0x1F);  // Blank in 24-hour mode
                    wait_ms(5);
                }
            }



                               // Button 2 (Decrement hour)
            if ((PINC & 0b00001000) == 0 && current_stateSA1 == STATE_1) {  // Button is pressed
                wait_ms(50);  // Debounce
                unsigned long press_duration = 0;
                int decremented = 0;

                while ((PINC & 0b00001000) == 0) {  // Button still pressed
                    wait_ms(10);
                    press_duration += 10;

                    // Update digits based on current hour
                    left_digit_hour = hour / 10;
                    right_digit_hour = hour % 10;

                    // Display logic - different for 12/24 hour modes
                    if (twenty_four) {
                        // 24-hour mode - always show leading zero
                        sendData(segmentMap(left_digit_hour), ~(1 << 0) & 0x1F);
                        wait_ms(5);
                    } else {
                        // 12-hour mode - no leading zero
                        if (hour >= 10) {
                            sendData(segmentMap(left_digit_hour), ~(1 << 0) & 0x1F);
                            wait_ms(5);
                        } else {
                            sendData(0x00, ~(1 << 0) & 0x1F);  // Clear left digit
                            wait_ms(5);
                        }
                    }

                    sendData(segmentMap(right_digit_hour), ~(1 << 1) & 0x1F);
                    wait_ms(5);

                    // AM/PM indicator only in 12-hour mode
                    if (!twenty_four) {
                        sendData(am_pm ? segmentMap(11) : 0x00, ~(1 << 4) & 0x1F);
                        wait_ms(5);
                    } else {
                        sendData(0x00, ~(1 << 4) & 0x1F);  // Blank in 24-hour mode
                        wait_ms(5);
                    }

                    // Hold logic (every 250ms)
                    if (press_duration % 250 == 0) {
                        if (twenty_four) {
                            // 24-hour mode decrement (23-0)
                            hour = (hour == 0) ? 23 : hour - 1;
                        } else {
                            // 12-hour mode decrement (with AM/PM toggle at 12)
                            if (hour == 1) {
                                hour = 12;
                            } else if (hour == 12) {
                                hour--;
                                am_pm = !am_pm;
                            } else {
                                hour--;
                            }
                        }
                        decremented = 1;
                    }
                    saveClockStateToEEPROM();
                }

                // Single short press
                if (press_duration < 250 && decremented == 0) {
                    if (twenty_four) {
                        // 24-hour mode decrement (23-0)
                        hour = (hour == 0) ? 23 : hour - 1;
                    } else {
                        // 12-hour mode decrement (with AM/PM toggle at 12)
                        if (hour == 1) {
                            hour = 12;
                        } else if (hour == 12) {
                            hour--;
                            am_pm = !am_pm;
                        } else {
                            hour--;
                        }
                    }
                }
                saveClockStateToEEPROM();

                // Final display update after decrement
                left_digit_hour = hour / 10;
                right_digit_hour = hour % 10;

                if (twenty_four) {
                    // 24-hour mode - always show leading zero
                    sendData(segmentMap(left_digit_hour), ~(1 << 0) & 0x1F);
                    wait_ms(5);
                } else {
                    // 12-hour mode - no leading zero
                    if (hour >= 10) {
                        sendData(segmentMap(left_digit_hour), ~(1 << 0) & 0x1F);
                        wait_ms(5);
                    } else {
                        sendData(0x00, ~(1 << 0) & 0x1F);
                        wait_ms(5);
                    }
                }

                sendData(segmentMap(right_digit_hour), ~(1 << 1) & 0x1F);
                wait_ms(5);

                // AM/PM indicator only in 12-hour mode
                if (!twenty_four) {
                    sendData(am_pm ? segmentMap(11) : 0x00, ~(1 << 4) & 0x1F);
                    wait_ms(5);
                } else {
                    sendData(0x00, ~(1 << 4) & 0x1F);  // Blank in 24-hour mode
                    wait_ms(5);
                }
            }



                    // Button 3 (Transition to next state)
                    if (((PINC & 0b00000010) == 0) && current_stateSA1 == STATE_1) {
                        wait_ms(50);
                        while ((PINC & 0b00000010) == 0);
                        current_stateSA1 = STATE_2;
                    }
                    break;

                    case STATE_2:
                        for (int i = 0; i < 250; i++) {
                            sendData(segmentMap(left_digit_minutes), ~(1 << 2) & 0x1F);
                            wait_ms(1);
                            sendData(segmentMap(right_digit_minutes), ~(1 << 3) & 0x1F);
                            wait_ms(1);

                            // Button for Incrementing Minutes (e.g., PINC bit 2 = 0b00000100)
                    if ((PINC & 0b00000100) == 0) {  // Button is pressed
                        wait_ms(50);  // Debounce
                        unsigned long press_duration = 0;  // <--- Declare it here
                        int incremented = 0;

                        while ((PINC & 0b00000100) == 0) {
                            wait_ms(10);
                            press_duration += 10;

                            // Refresh the display during hold
                            sendData(segmentMap(left_digit_minutes), ~(1 << 2) & 0x1F);
                            wait_ms(5);
                            sendData(segmentMap(right_digit_minutes), ~(1 << 3) & 0x1F);
                            wait_ms(5);

                            // Long press increment every 1000ms
                            if (press_duration % 250 == 0) {
                                minutes = (minutes + 1) % 60;
                                left_digit_minutes = minutes / 10;
                                right_digit_minutes = minutes % 10;
                                incremented = 1;
                            }
                        }
                        saveClockStateToEEPROM();

                        // If it was just a tap (short press), increment once
                        if (press_duration < 250 && incremented == 0) {
                            minutes = (minutes + 1) % 60;
                            left_digit_minutes = minutes / 10;
                            right_digit_minutes = minutes % 10;
                        }
                        saveClockStateToEEPROM();
                    }




                                            // Button for Decrementing Minutes (e.g., PINC bit 3 = 0b00001000)
                if ((PINC & 0b00001000) == 0) {  // Button is pressed
                    wait_ms(50);  // Debounce
                    unsigned long press_duration = 0;  // <--- Declare it here
                    int decremented = 0;

                    while ((PINC & 0b00001000) == 0) {  // Button still pressed
                        wait_ms(10);
                        press_duration += 10;

                        // Refresh the display during hold
                        sendData(segmentMap(left_digit_minutes), ~(1 << 2) & 0x1F);
                        wait_ms(5);
                        sendData(segmentMap(right_digit_minutes), ~(1 << 3) & 0x1F);
                        wait_ms(5);

                        // Long press decrement every 1000ms
                        if (press_duration % 250 == 0) {
                            if (minutes == 0) {
                                minutes = 59;
                            } else {
                                minutes--;
                            }
                            left_digit_minutes = minutes / 10;
                            right_digit_minutes = minutes % 10;
                            decremented = 1;
                        }
                    }
                    saveClockStateToEEPROM();

                    // If it was just a tap (short press), decrement once
                    if (press_duration < 250 && decremented == 0) {
                        if (minutes == 0) {
                            minutes = 59;
                        } else {
                            minutes--;
                        }
                        left_digit_minutes = minutes / 10;
                        right_digit_minutes = minutes % 10;
                    }
                    saveClockStateToEEPROM();
}


                            if ((PINC & 0b00000010) == 0) {
                                wait_ms(50);
                                while ((PINC & 0b00000010) == 0);
                                current_stateSA1 = STATE_0;
                                break;
                            }
                        }
                        break;
                }
                break;

            case STATE_1:;
                unsigned long start_time = millis;
                unsigned long duration = (readAtoD() * 990.0 / 1023.0) + 10; // Maps 0-1023 to 10-1000ms

                while (millis - start_time < duration) {
                    sendData(segmentMap(left_digit_minutes), ~(1 << 0) & 0x1F);
                    wait_ms(1);
                    sendData(segmentMap(right_digit_minutes) | 0x80, ~(1 << 1) & 0x1F); 
                    wait_ms(1);
                    sendData(segmentMap(left_digit_seconds), ~(1 << 2) & 0x1F);
                    wait_ms(1);
                    sendData(segmentMap(right_digit_seconds), ~(1 << 3) & 0x1F);
                    wait_ms(1);
                    if (am_pm == 1){
                                 sendData(segmentMap(11), ~(1 << 4) & 0x1F);
                                 wait_ms(1);
                            }else{
                                sendData(0x00, ~(1 << 4) & 0x1F);
                                wait_ms(1);
                            }

                    if ((PINC & 0b00001000) == 0) {
                        wait_ms(50);
                        while ((PINC & 0b00001000) == 0);
                        current_stateSA3 = STATE_0;
                        break;
                    }
                }

                    if (seconds == 59 && minutes == 59 && hour == 11) {
                        // Toggle AM/PM and reset time to 12:00:00
                        am_pm = !am_pm;  // Toggle AM/PM
                        hour = 12;
                        minutes = 0;
                        seconds = 0;
                    } else if (seconds == 59 && minutes == 59 && hour == 12) {
                        // Reset to 1:00:00 if it's 12:59:59
                        seconds = 0;
                        minutes = 0;
                        hour = 1;
                    } else if (seconds == 59 && minutes == 59) {
                        // Increment hour and reset minutes and seconds
                        hour++;
                        seconds = 0;
                        minutes = 0;
                    } else if (seconds == 59) {
                        // Increment minutes and reset seconds
                        seconds = 0;
                        minutes++;
                    } else {
                        // Increment seconds
                        seconds++;
                    }
                saveClockStateToEEPROM();
                break;
        }
    }
}
