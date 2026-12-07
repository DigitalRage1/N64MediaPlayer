#include <stdio.h>
#include <string.h>
#include <libdragon.h>

#define SD_ROOT "sd://"
#define PATH_CAPACITY 512
#define ENTRY_CAPACITY 64
#define VISIBLE_ENTRIES 16

typedef struct {
    char name[256];
    int type;
} media_entry_t;

typedef struct {
    bool paused;
} playback_state_t;

static char current_dir[PATH_CAPACITY] = SD_ROOT;
static media_entry_t entries[ENTRY_CAPACITY];
static int entry_count;
static int selection;
static int page_start;
static bool truncated;
static char status_line[96];

static bool has_h264_extension(const char *name)
{
    size_t length = strlen(name);
    if (length < 5) {
        return false;
    }

    const char *extension = name + length - 5;
    return extension[0] == '.' &&
           (extension[1] == 'h' || extension[1] == 'H') &&
           (extension[2] == '2') &&
           (extension[3] == '6') &&
           (extension[4] == '4');
}

static bool refresh_entries(void)
{
    dir_t entry;
    int result = dir_findfirst(current_dir, &entry);
    entry_count = 0;
    selection = 0;
    page_start = 0;
    truncated = false;

    if (result == -1) {
        snprintf(status_line, sizeof(status_line), "0 supported item(s)");
        return true;
    }
    if (result != 0) {
        snprintf(status_line, sizeof(status_line),
                 "Cannot read %.64s (error %d)", current_dir, result);
        return false;
    }

    for (;;) {
        if (entry.d_type == DT_DIR ||
            (entry.d_type == DT_REG && has_h264_extension(entry.d_name))) {
            if (entry_count == ENTRY_CAPACITY) {
                truncated = true;
                break;
            }

            snprintf(entries[entry_count].name,
                     sizeof(entries[entry_count].name), "%s", entry.d_name);
            entries[entry_count].type = entry.d_type;
            entry_count++;
        }

        result = dir_findnext(current_dir, &entry);
        if (result < 0) {
            if (result != -1) {
                snprintf(status_line, sizeof(status_line),
                         "Directory read error %d", result);
                return false;
            }
            break;
        }
    }

    snprintf(status_line, sizeof(status_line), "%d supported item(s)%s",
             entry_count, truncated ? " - list capped at 64" : "");
    return true;
}

static void draw_menu(void)
{
    if (selection < page_start) {
        page_start = selection;
    } else if (selection >= page_start + VISIBLE_ENTRIES) {
        page_start = selection - VISIBLE_ENTRIES + 1;
    }

    console_clear();
    printf("N64 MEDIA PLAYER  |  SD: %.40s\n", current_dir);
    printf("A: open/play   B: parent   START: stop video playback\n");
    printf("D-pad: select | raw H.264 stream + matching .wav64\n\n");

    if (entry_count == 0) {
        printf("No supported videos or folders here.\n");
    } else {
        int end = page_start + VISIBLE_ENTRIES;
        if (end > entry_count) {
            end = entry_count;
        }

        for (int i = page_start; i < end; i++) {
            printf("%c %s%s\n", i == selection ? '>' : ' ',
                   entries[i].name,
                   entries[i].type == DT_DIR ? "/" : "");
        }
    }

    printf("\n%s\n", status_line);
    console_render();
}

static bool enter_directory(const char *name)
{
    char next_dir[PATH_CAPACITY];
    int written = snprintf(next_dir, sizeof(next_dir), "%s%s/",
                           current_dir, name);
    if (written < 0 || (size_t)written >= sizeof(next_dir)) {
        snprintf(status_line, sizeof(status_line), "Directory path is too long");
        return false;
    }
    memcpy(current_dir, next_dir, (size_t)written + 1);
    return true;
}

static void go_to_parent(void)
{
    size_t root_length = strlen(SD_ROOT);
    size_t length = strlen(current_dir);
    if (length <= root_length) {
        return;
    }

    if (current_dir[length - 1] == '/') {
        current_dir[--length] = '\0';
    }
    while (length > root_length && current_dir[length - 1] != '/') {
        current_dir[--length] = '\0';
    }
    current_dir[length] = '\0';
}

static void playback_osd(void *context, int frame_idx, float time_sec,
                         fmv_control_t *control)
{
    (void)frame_idx;
    playback_state_t *state = context;
    joypad_poll();
    joypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);

    if (pressed.start) {
        control->stop(control);
    }
    if (pressed.a) {
        state->paused = !state->paused;
        control->pause(control, state->paused);
    }
    if (pressed.d_left) {
        control->seek_time(control, time_sec - 10.0f, false);
    }
    if (pressed.d_right) {
        control->seek_time(control, time_sec + 10.0f, false);
    }
}

static void play_selected(void)
{
    char filename[PATH_CAPACITY];
    int written = snprintf(filename, sizeof(filename), "%s%s",
                           current_dir, entries[selection].name);
    if (written < 0 || (size_t)written >= sizeof(filename)) {
        snprintf(status_line, sizeof(status_line), "Video path is too long");
        return;
    }

    playback_state_t state = { .paused = false };
    console_close();
    fmv_play(filename, &(fmv_parms_t){
        .disable_subtitles = true,
        .osd_callback = playback_osd,
        .osd_ctx = &state,
        .decode_ahead_pics = 4,
    });
    console_init();
    console_set_render_mode(RENDER_MANUAL);
    snprintf(status_line, sizeof(status_line),
             "Playback ended. A/V sidecar: same-name .wav64");
}

int main(void)
{
    joypad_init();
    rdpq_init();

    console_init();
    console_set_render_mode(RENDER_MANUAL);

    audio_init(32000, AUDIO_DEFAULT_LATENCY);
    mixer_init(8);
    video_register_codec(&h264_codec);
    refresh_entries();

    for (;;) {
        draw_menu();
        joypad_poll();
        joypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);

        if (pressed.d_up && selection > 0) {
            selection--;
        }
        if (pressed.d_down && selection + 1 < entry_count) {
            selection++;
        }
        if (pressed.b) {
            go_to_parent();
            refresh_entries();
        }
        if (pressed.a && entry_count > 0) {
            if (entries[selection].type == DT_DIR) {
                if (enter_directory(entries[selection].name)) {
                    refresh_entries();
                }
            } else {
                play_selected();
            }
        }

        wait_ms(16);
    }
}
