#include <cstdio>

// Test runners defined in the individual test files
extern int run_config_loader_tests();
extern int run_state_machine_tests();
extern int run_backoff_tests();
extern int run_metrics_tests();
extern int run_monitor_detector_tests();
extern int run_audio_pipeline_tests();
extern int run_log_sink_tests();
extern int run_time_utils_tests();
extern int run_frame_rotate_tests();
extern int run_scaled_output_tests();

// Runs every test module in order; a failing VERIFY exits the process with status 1.
int main() {
    printf("=== screen-relay Unit Tests ===\n");
    run_config_loader_tests();
    run_state_machine_tests();
    run_backoff_tests();
    run_metrics_tests();
    run_monitor_detector_tests();
    run_audio_pipeline_tests();
    run_log_sink_tests();
    run_time_utils_tests();
    run_frame_rotate_tests();
    run_scaled_output_tests();
    printf("\nAll tests passed.\n");
    return 0;
}
