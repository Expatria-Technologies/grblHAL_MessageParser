/*
 * test_parser.c - host tests for the serial message parser
 *
 * Feeds complete and damaged grblHAL output through grblPollSerial() the same way a
 * HAL layer would, and checks the resulting grbl_data_t.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "parser.h"

static const char *rx = "";
static grbl_data_t *grbl;
static unsigned reports, failures;

int16_t serial_getC (void)
{
    return *rx ? (uint8_t)*rx++ : SERIAL_NO_DATA;
}

uint32_t lcd_systicks (void)
{
    return 0;
}

static void on_report (char *line)
{
    reports++;
}

static void feed (const char *data)
{
    rx = data;
    grblPollSerial();
}

#define CHECK(cond) do { if(!(cond)) { failures++; printf("%s:%d: failed: %s\n", __func__, __LINE__, #cond); } } while(0)
#define NEAR(a, b) (fabsf((a) - (b)) < 0.0005f)

static void test_full_report (void)
{
    feed("<Idle|MPos:1.500,-2.250,3.125|Bf:100,1023|FS:500,8000,7950|Pn:XP|WCO:0.500,-0.250,0.125"
         "|WCS:G55|Ov:120,50,80|A:SFM|MPG:1|H:1,7|T:0|TLR:0|FW:grblHAL>\r\n");

    CHECK(reports == 1);
    CHECK(grbl->grbl.state == SystemState_Idle);
    CHECK(grbl->n_axis == 3);
    CHECK(NEAR(grbl->position.x, 1.5f) && NEAR(grbl->position.y, -2.25f) && NEAR(grbl->position.z, 3.125f));
    CHECK(NEAR(grbl->offset.x, 0.5f) && NEAR(grbl->offset.y, -0.25f) && NEAR(grbl->offset.z, 0.125f));
    CHECK(NEAR(grbl->feed_rate, 500.0f));
    CHECK(NEAR(grbl->spindle.rpm_programmed, 8000.0f) && NEAR(grbl->spindle.rpm_actual, 7950.0f));
    CHECK(!strcmp(grbl->pins, "XP"));
    CHECK(grbl->wcs == CoordinateSystem_G55);
    CHECK(grbl->override.feed_rate == 120);
    CHECK(grbl->override.rapid_rate == 50);
    CHECK(grbl->override.spindle_rpm == 80); // used to be a copy of the rapid override
    CHECK(grbl->spindle.state.on && !grbl->spindle.state.ccw);
    CHECK(grbl->coolant.flood && grbl->coolant.mist);
    CHECK(grbl->mpgMode);
    CHECK(grbl->homed && grbl->homedAxes.mask == 7);
    CHECK(grbl->changed.modes);
}

static void test_a_axis (void)
{
    feed("<Jog|MPos:1.000,2.000,3.000,4.000|WCO:0.000,0.000,0.000,1.500|FS:100,0>\n");

    CHECK(grbl->grbl.state == SystemState_Jog);
    CHECK(grbl->n_axis == 4);
    CHECK(NEAR(grbl->position.a, 4.0f));
    CHECK(NEAR(grbl->offset.a, 1.5f));
    CHECK(grbl->changed.apos);

    // Axes above the fourth are ignored
    feed("<Jog|MPos:1.000,2.000,3.000,5.000,6.000,7.000|FS:100,0>\n");
    CHECK(grbl->n_axis == 4);
    CHECK(NEAR(grbl->position.a, 5.0f));
}

static void test_work_position (void)
{
    feed("<Idle|WPos:9.000,8.000,7.000|FS:0,0|WCO:1.000,1.000,1.000>\n");

    CHECK(grbl->useWPos);
    CHECK(NEAR(grbl->position.x, 9.0f));
    CHECK(grbl->offset.x == 0.0f && grbl->offset.y == 0.0f && grbl->offset.z == 0.0f);

    feed("<Idle|MPos:9.000,8.000,7.000|FS:0,0|WCO:1.000,1.000,1.000>\n");
    CHECK(!grbl->useWPos);
    CHECK(NEAR(grbl->offset.x, 1.0f));
}

static void test_wcs (void)
{
    static const struct { const char *report; coord_system_id_t id; } wcs[] = {
        { "<Idle|MPos:0,0,0|WCS:G54>\n",   CoordinateSystem_G54 },
        { "<Idle|MPos:0,0,0|WCS:G59>\n",   CoordinateSystem_G59 },
        { "<Idle|MPos:0,0,0|WCS:G59.1>\n", CoordinateSystem_G59_1 },
        { "<Idle|MPos:0,0,0|WCS:G59.3>\n", CoordinateSystem_G59_3 },
        { "<Idle|MPos:0,0,0|WCS:G59.4>\n", CoordinateSystem_G59_3 }, // invalid, unchanged
        { "<Idle|MPos:0,0,0|WCS:>\n",      CoordinateSystem_G59_3 }
    };

    for(unsigned i = 0; i < sizeof(wcs) / sizeof(wcs[0]); i++) {
        feed(wcs[i].report);
        CHECK(grbl->wcs == wcs[i].id);
    }
}

static void test_states (void)
{
    feed("<Hold:1|MPos:0,0,0|FS:0,0>\n");
    CHECK(grbl->grbl.state == SystemState_Hold && grbl->grbl.substate == 1);
    feed("<Alarm:9|MPos:0,0,0|FS:0,0|H:0>\n");
    CHECK(grbl->grbl.state == SystemState_Alarm && grbl->grbl.substate == 9);
    CHECK(!grbl->homed);
    feed("<Tool|MPos:0,0,0|FS:0,0>\n");
    CHECK(grbl->grbl.state == SystemState_ToolChange);
    feed("<Run|MPos:0,0,0|F:250>\n"); // F: is used when spindle speed is not variable
    CHECK(grbl->grbl.state == SystemState_Cycle && NEAR(grbl->feed_rate, 250.0f));
    feed("<Idle|MPos:0,0,0|FS:0,0>\n");
    CHECK(grbl->grbl.state == SystemState_Idle);
}

static void test_messages (void)
{
    feed("ALARM:1\r\n");
    CHECK(grbl->alarm == 1);
    feed("error:79\r\n");
    CHECK(grbl->error == 79);
    feed("ok\r\n");
    CHECK(grbl->error == 0 && grbl->alarm == 0);
    feed("[MSG:Reset to continue]\r\n");
    CHECK(!strcmp(grbl->message, "Reset to continue"));
    feed("GrblHAL 1.1f ['$' or '$HELP' for help]\r\n");
    CHECK(grbl->changed.reset);
}

static void test_short_fields (void)
{
    feed("<Idle|MPos:1.000,2.000,3.000|Ov:100,100,100>\n");
    // One or two values used to dereference a null pointer
    feed("<Idle|MPos:9.0>\n");
    feed("<Idle|MPos:9.0,9.0>\n");
    feed("<Idle|MPos:1.000,2.000,3.000|WCO:5.0|Ov:55|FS:|H:|A:|Pn:>\n");
    CHECK(NEAR(grbl->position.x, 1.0f) && NEAR(grbl->position.y, 2.0f));
    CHECK(grbl->override.feed_rate == 100);
    // Longer than the pins buffer
    feed("<Idle|MPos:1.000,2.000,3.000|Pn:XYZABCUVWPRHSDLTEOFMIJKabcdefghijklmnopqrstuvwxyz>\n");
    CHECK(strlen(grbl->pins) == MAX_PINS_LENGTH - 1);
}

// A report cut off at any point must neither crash nor change anything.
static void test_truncated (void)
{
    static const char good[] = "<Idle|MPos:1.000,2.000,3.000|FS:0,0|WCO:0.000,0.000,0.000|Ov:100,100,100|WCS:G54>";
    static const char other[] = "<Run|MPos:71.000,72.000,73.000|FS:900,1000,1000|WCO:4.000,5.000,6.000|Ov:110,50,120|WCS:G57|A:SF|H:1>";
    char line[256];

    feed(good); feed("\n");
    for(size_t len = 1; len < sizeof(other) - 1; len++) {
        memcpy(line, other, len);
        strcpy(&line[len], "\n");
        feed(line);
        CHECK(grbl->grbl.state == SystemState_Idle);
        CHECK(NEAR(grbl->position.x, 1.0f) && grbl->override.feed_rate == 100);

        // The newline was lost as well, the next report follows directly
        memcpy(line, other, len);
        strcpy(&line[len], good);
        feed(line); feed("\n");
        CHECK(NEAR(grbl->position.x, 1.0f) && NEAR(grbl->position.z, 3.0f));
    }
}

int main (void)
{
    grbl = setGrblReceiveCallback(on_report);

    test_full_report();
    test_a_axis();
    test_work_position();
    test_wcs();
    test_states();
    test_messages();
    test_short_fields();
    test_truncated();

    printf("%s\n", failures ? "FAILED" : "all parser tests passed");

    return failures != 0;
}
