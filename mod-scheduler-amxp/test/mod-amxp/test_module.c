/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2022 SoftAtHome
**
** Redistribution and use in source and binary forms, with or
** without modification, are permitted provided that the following
** conditions are met:
**
** 1. Redistributions of source code must retain the above copyright
** notice, this list of conditions and the following disclaimer.
**
** 2. Redistributions in binary form must reproduce the above
** copyright notice, this list of conditions and the following
** disclaimer in the documentation and/or other materials provided
** with the distribution.
**
** Subject to the terms and conditions of this license, each
** copyright holder and contributor hereby grants to those receiving
** rights under this license a perpetual, worldwide, non-exclusive,
** no-charge, royalty-free, irrevocable (except for failure to
** satisfy the conditions of this license) patent license to make,
** have made, use, offer to sell, sell, import, and otherwise
** transfer this software, where such license applies only to those
** patent claims, already acquired or hereafter acquired, licensable
** by such copyright holder or contributor that are necessarily
** infringed by:
**
** (a) their Contribution(s) (the licensed copyrights of copyright
** holders and non-copyrightable additions of contributors, in
** source or binary form) alone; or
**
** (b) combination of their Contribution(s) with the work of
** authorship to which such Contribution(s) was added by such
** copyright holder or contributor, if, at the time the Contribution
** is added, such addition causes such combination to be necessarily
** infringed. The patent license shall not apply to any other
** combinations which include the Contribution.
**
** Except as expressly stated above, no rights or licenses from any
** copyright holder or contributor is granted under this license,
** whether expressly, by implication, estoppel or otherwise.
**
** DISCLAIMER
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND
** CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES,
** INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
** MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
** DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR
** CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
** SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
** LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF
** USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
** AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
** LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
** ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
** POSSIBILITY OF SUCH DAMAGE.
**
****************************************************************************/
#include <stdio.h>
#include <stdlib.h>

#include <amxc/amxc.h>
#include <amxc/amxc_macros.h>
#include <amxp/amxp.h>

#include <amxd/amxd_dm.h>
#include <amxd/amxd_object.h>
#include <amxd/amxd_transaction.h>

#include <amxo/amxo.h>
#include <amxm/amxm.h>
#include <debug/sahtrace.h>
#include <debug/sahtrace_macros.h>

#include <amxut/amxut_timer.h>

#include "test_module.h"
#include "../common/mock.h"
#include "../../include_priv/mod_scheduler_amxp.h"

#define MOD_NAME "target_module"
#define MOD_PATH "../modules_under_test/" MOD_NAME ".so"

#define UNUSED __attribute__((unused))

static amxd_dm_t dm;
static amxo_parser_t parser;
static int callback_start_triggered = 0;
static int callback_end_triggered = 0;

static void handle_events(void) {
    while(amxp_signal_read() == 0) {
    }
}

static int dummy_func_start(UNUSED const char* function_name,
                            UNUSED UNUSED amxc_var_t* args,
                            UNUSED amxc_var_t* ret) {
    int rv = 0;
    const char* phys_address = GET_CHAR(args, "PhysAddress");
    printf("Start dummy entered, Physical Address passed: %s\n", phys_address);
    callback_start_triggered++;

    return rv;
}

static int dummy_func_end(UNUSED const char* function_name,
                          UNUSED UNUSED amxc_var_t* args,
                          UNUSED amxc_var_t* ret) {
    int rv = 0;
    const char* phys_address = GET_CHAR(args, "PhysAddress");
    printf("End dummy entered, Physical Address passed: %s\n", phys_address);
    callback_end_triggered++;

    return rv;
}

static void read_sigalrm(void) {
    sigset_t mask;
    int sfd;
    struct signalfd_siginfo fdsi;
    ssize_t s;

    sigemptyset(&mask);
    sigaddset(&mask, SIGALRM);

    sigprocmask(SIG_BLOCK, &mask, NULL);

    sfd = signalfd(-1, &mask, 0);
    s = read(sfd, &fdsi, sizeof(struct signalfd_siginfo));
    assert_int_equal(s, sizeof(struct signalfd_siginfo));
    if(fdsi.ssi_signo == SIGALRM) {
        printf("Got SIGALRM\n");
    } else {
        printf("Read unexpected signal\n");
    }
}

int test_setup(UNUSED void** state) {
    amxd_object_t* root_obj = NULL;
    amxm_module_t* mod = NULL;
    int rv = -1;

    sahTraceOpen("test", TRACE_TYPE_STDERR);
    sahTraceSetLevel(TRACE_LEVEL_ERROR);
    sahTraceSetTimeFormat(TRACE_TIME_APP_SECONDS);

    assert_int_equal(amxd_dm_init(&dm), amxd_status_ok);
    assert_int_equal(amxo_parser_init(&parser), 0);

    root_obj = amxd_dm_get_root(&dm);
    assert_non_null(root_obj);

    // Load dummy modules
    rv = amxm_module_register(&mod, NULL, "host-scheduler");
    rv |= amxm_module_add_function(mod, "ac-start-interval", dummy_func_start);
    rv |= amxm_module_add_function(mod, "ac-end-interval", dummy_func_end);

    handle_events();
    return rv;
}

int test_teardown(UNUSED void** state) {
    amxo_parser_clean(&parser);
    amxd_dm_clean(&dm);
    sahTraceClose();
    return 0;
}

void test_can_load_module(UNUSED void** state) {
    amxm_shared_object_t* so = NULL;
    assert_int_equal(amxm_so_open(&so, "target_module", "../modules_under_test/target_module.so"), 0);
}

void test_has_functions(UNUSED void** state) {
    assert_true(amxm_has_function(MOD_NAME, MOD_SCHEDULER_CTRL, "scheduler-init"));
    assert_true(amxm_has_function(MOD_NAME, MOD_SCHEDULER_CTRL, "scheduler-clean"));
    assert_true(amxm_has_function(MOD_NAME, MOD_SCHEDULER_CTRL, "scheduler-reset"));
    assert_true(amxm_has_function(MOD_NAME, MOD_SCHEDULER_CTRL, "scheduler-add-schedule"));
    assert_true(amxm_has_function(MOD_NAME, MOD_SCHEDULER_CTRL, "scheduler-remove-schedule"));
}

void test_can_init(UNUSED void** state) {
    amxc_var_t var;
    amxc_var_t ret;

    amxc_var_init(&var);
    amxc_var_init(&ret);
    amxc_var_set_type(&var, AMXC_VAR_ID_HTABLE);

    assert_int_equal(amxm_execute_function(MOD_NAME, MOD_SCHEDULER_CTRL, "scheduler-init", &var, &ret), 0);

    amxc_var_clean(&var);
    amxc_var_clean(&ret);
}

void test_can_reset(UNUSED void** state) {
    amxc_var_t var;
    amxc_var_t ret;

    amxc_var_init(&var);
    amxc_var_init(&ret);
    amxc_var_set_type(&var, AMXC_VAR_ID_HTABLE);

    assert_int_not_equal(amxm_execute_function(MOD_NAME, MOD_SCHEDULER_CTRL, "scheduler-reset", &var, &ret), 0);
    amxc_var_add_new_key_cstring_t(&var, "Alias", "Test");

    assert_int_equal(amxm_execute_function(MOD_NAME, MOD_SCHEDULER_CTRL, "scheduler-reset", &var, &ret), 0);

    amxc_var_clean(&var);
    amxc_var_clean(&ret);
}

void test_add_schedule(UNUSED void** state) {
    amxc_var_t schedule;
    amxc_var_t ret;
    amxc_ts_t now;
    char current[64];
    int hours;
    int minutes;
    char start_time[6];

    amxc_var_init(&ret);
    amxc_var_init(&schedule);

    amxc_var_set_type(&schedule, AMXC_VAR_ID_HTABLE);

    amxc_ts_now(&now);
    amxc_ts_to_local(&now);
    now.sec += 60;   // Move 1 min forward

    amxc_ts_format(&now, current, 64);
    hours = atoi(&current[11]);
    minutes = atoi(&current[14]);
    sprintf(start_time, "%02d:%02d", hours, minutes);
    printf("Setting timer for: %s\n", start_time);

    callback_start_triggered = 0;
    callback_end_triggered = 0;

    amxc_var_add_key(cstring_t, &schedule, "Alias", "Test");
    assert_int_not_equal(amxm_execute_function(MOD_NAME, MOD_SCHEDULER_CTRL, "scheduler-add-schedule", &schedule, &ret), 0);
    amxc_var_add_key(cstring_t, &schedule, "Day", "Monday,Tuesday,Wednesday,Thursday,Friday,Saturday,Sunday");
    assert_int_not_equal(amxm_execute_function(MOD_NAME, MOD_SCHEDULER_CTRL, "scheduler-add-schedule", &schedule, &ret), 0);
    amxc_var_add_key(cstring_t, &schedule, "StartTime", start_time);
    assert_int_not_equal(amxm_execute_function(MOD_NAME, MOD_SCHEDULER_CTRL, "scheduler-add-schedule", &schedule, &ret), 0);
    amxc_var_add_key(int32_t, &schedule, "Duration", 10);
    amxc_var_add_key(cstring_t, &schedule, "PhysAddress", "00-11-22-33-44-55");
    amxc_var_add_key(cstring_t, &schedule, "AccessPolicy", "Allow");

    assert_int_equal(amxm_execute_function(MOD_NAME, MOD_SCHEDULER_CTRL, "scheduler-add-schedule", &schedule, &ret), 0);

    amxp_timers_calculate();
    amxp_timers_check();

    printf("Expecting an start interval trigger\n");
    handle_events();
    read_sigalrm();
    amxp_timers_calculate();
    amxp_timers_check();
    handle_events();
    assert_int_equal(callback_start_triggered, 1);

    printf("Expecting an end interval trigger\n");
    handle_events();
    read_sigalrm();
    amxp_timers_calculate();
    amxp_timers_check();
    handle_events();
    assert_int_equal(callback_end_triggered, 1);

    amxc_var_clean(&schedule);
    amxc_var_clean(&ret);
}

void test_remove_schedule(UNUSED void** state) {
    amxc_var_t schedule;
    amxc_var_t ret;

    amxc_var_init(&ret);
    amxc_var_init(&schedule);

    amxc_var_set_type(&schedule, AMXC_VAR_ID_HTABLE);

    // First, add a function
    amxc_var_add_key(cstring_t, &schedule, "Alias", "Test");
    amxc_var_add_key(cstring_t, &schedule, "Day", "Saturday");
    amxc_var_add_key(cstring_t, &schedule, "StartTime", "23:59");
    amxc_var_add_key(int32_t, &schedule, "Duration", 3660);
    assert_int_equal(amxm_execute_function(MOD_NAME, MOD_SCHEDULER_CTRL, "scheduler-add-schedule", &schedule, &ret), 0);

    amxc_var_add_new_key_cstring_t(&schedule, "Alias", "Test");
    assert_int_equal(amxm_execute_function(MOD_NAME, MOD_SCHEDULER_CTRL, "scheduler-remove-schedule", &schedule, &ret), 0);

    amxc_var_clean(&schedule);
    amxc_var_clean(&ret);
}

void test_can_clean(UNUSED void** state) {
    amxc_var_t var;
    amxc_var_t ret;

    amxc_var_init(&var);
    amxc_var_init(&ret);
    amxc_var_set_type(&var, AMXC_VAR_ID_HTABLE);

    assert_int_equal(amxm_execute_function(MOD_NAME, MOD_SCHEDULER_CTRL, "scheduler-clean", &var, &ret), 0);

    amxc_var_clean(&var);
    amxc_var_clean(&ret);
}

void test_can_close_module(UNUSED void** state) {
    assert_int_equal(amxm_close_all(), 0);
}
