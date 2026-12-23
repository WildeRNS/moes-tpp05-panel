#ifndef PANEL_ASSISTANT_H
#define PANEL_ASSISTANT_H

/* Start the voice-assistant thread (wake word -> HA Assist WS -> TTS playback). */
void assistant_start(const char *ha_host, int ha_port, const char *ha_token,
                     const char *wake_host, int wake_port);

/* Implemented by main.c: request screen wake from the UI thread. */
void assistant_on_wake(void);

/* Implemented by main.c: full-screen assistant overlay state. */
enum {
    ASSIST_UI_IDLE = 0,
    ASSIST_UI_LISTENING,
    ASSIST_UI_THINKING,
    ASSIST_UI_SPEAKING,
    ASSIST_UI_ERROR
};
void assistant_ui_set_state(int state);
void assistant_ui_set_heard(const char *text);
void assistant_ui_set_answer(const char *text);

/* Implemented by main.c (settings + Kyiv schedule):
 * assistant_mic_enabled  = assistant_on && mic_on
 * assistant_schedule_active = now is inside [assist_start, assist_end)
 * assistant_listen_allowed = mic_enabled && schedule_active */
int assistant_mic_enabled(void);
int assistant_schedule_active(void);
int assistant_listen_allowed(void);

#endif
