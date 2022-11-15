/****************************************************************************
**
** Copyright (c) 2021 SoftAtHome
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

#include "mod_scheduler_crontab.h"

#include <stdio.h>
#include <stdlib.h>
#include <amxc/amxc_macros.h>

#include <string.h>
#include <amxp/amxp_signal.h>
#include <amxp/amxp_slot.h>
#include <amxp/amxp_expression.h>
#include <amxd/amxd_dm.h>
#include <amxd/amxd_object.h>
#include <amxd/amxd_object_expression.h>
#include <amxd/amxd_transaction.h>
#include <amxb/amxb.h>
#include <amxd/amxd_types.h>
#include <amxm/amxm.h>

#include <amxo/amxo.h>
#include <amxo/amxo_mibs.h>
#include <amxo/amxo_save.h>


#include <debug/sahtrace.h>
#include <debug/sahtrace_macros.h>

#define ME "scheduler-crontab"


struct _mod_crontab {
    amxm_shared_object_t* so;
};

static struct _mod_crontab scheduler_crontab;

typedef struct daytime {
    int day;
    int hour;
    int minute;
} daytime_t;

static int day_string_to_number(amxc_string_t* day_str) {
    int day = 7;
    if(amxc_string_search(day_str, "Monday", 0) == 0) {
        day = 1;
    } else if(amxc_string_search(day_str, "Tuesday", 0) == 0) {
        day = 2;
    } else if(amxc_string_search(day_str, "Wednesday", 0) == 0) {
        day = 3;
    } else if(amxc_string_search(day_str, "Thursday", 0) == 0) {
        day = 4;
    } else if(amxc_string_search(day_str, "Friday", 0) == 0) {
        day = 5;
    } else if(amxc_string_search(day_str, "Saturday", 0) == 0) {
        day = 6;
    } else if(amxc_string_search(day_str, "Sunday", 0) == 0) {
        day = 0;
    }
    return day;
}
static int calculate_daytime(amxc_string_t* day_str, amxc_string_t* strstart, int duration, daytime_t* start, daytime_t* end) {

    start->day = day_string_to_number(day_str);
    end->day = day_string_to_number(day_str);

    start->hour = atoi(amxc_string_get(strstart, 0));
    start->minute = atoi(amxc_string_get(strstart, 3));
    if(duration == 0) {
        end->day += 1;
    } else {
        end->hour = (duration / 3600);
        end->minute = (duration - (3600 * end->hour)) / 60;
        end->hour += start->hour;
        end->minute += start->minute;

        if(end->minute > 59) {
            end->minute -= 60;
            end->hour += 1;
        }
        if(end->hour > 23) {
            end->hour -= 24;
            end->day += 1;
        }
    }
    if(end->day == 7) {
        end->day = 0;
    }

    SAH_TRACEZ_INFO(ME, "start: Day: %i, %02i:%02i - End: Day: %i, %02i:%02i", start->day, start->hour, start->minute, end->day, end->hour, end->minute);

    return 0;
}

static int build_cron_jobs(amxc_var_t* args, amxc_string_t* start_cmd, amxc_string_t* end_cmd) {
    amxc_string_t day_str;
    amxc_string_t start_time;
    daytime_t start;
    daytime_t end;

    end.day = 0;
    end.hour = 0;
    end.minute = 0;
    start.day = 0;
    start.hour = 0;
    start.minute = 0;
    amxc_string_init(&day_str, 0);
    amxc_string_init(&start_time, 0);

    amxc_string_setf(&day_str, "%s", GET_CHAR(args, "Day"));
    amxc_string_setf(&start_time, "%s", GET_CHAR(args, "StartTime"));

    calculate_daytime(&day_str, &start_time, GET_INT32(args, "Duration"), &start, &end);

    amxc_string_prependf(start_cmd, "%i %i ", start.minute, start.hour);
    amxc_string_prependf(end_cmd, "%i %i ", end.minute, end.hour);
    amxc_string_appendf(start_cmd, " %i %s", start.day, GET_CHAR(args, "StartCommand"));
    amxc_string_appendf(end_cmd, " %i %s", end.day, GET_CHAR(args, "EndCommand"));

    amxc_string_clean(&day_str);
    amxc_string_clean(&start_time);

    return 0;
}

static int check_arguments(amxc_var_t* args) {
    int rv = -1;
    when_null_trace(GET_ARG(args, "Day"), exit, ERROR, "'Day' Missing from Arguments");
    when_null_trace(GET_ARG(args, "StartTime"), exit, ERROR, "'StartTime' Missing from Arguments");
    when_false_trace(strcmp(GET_CHAR(args, "StartTime"), ""), exit, ERROR, "'StartTime' not defined in Arguments");
    when_null_trace(GET_ARG(args, "Duration"), exit, ERROR, "'Duration' Missing from Arguments");
    when_null_trace(GET_ARG(args, "StartCommand"), exit, ERROR, "'StartCommand' Missing from Arguments");
    when_null_trace(GET_ARG(args, "EndCommand"), exit, ERROR, "'EndCommand' Missing from Arguments");
    rv = 0;
exit:
    return rv;
}

int scheduler_init_crontab(UNUSED const char* function_name,
                           UNUSED amxc_var_t* args,
                           UNUSED amxc_var_t* ret) {
    SAH_TRACEZ_INFO(ME, "scheduler_init_crontab");
    return 0;
}

int scheduler_clean_crontab(UNUSED const char* function_name,
                            UNUSED amxc_var_t* args,
                            UNUSED amxc_var_t* ret) {
    SAH_TRACEZ_INFO(ME, "scheduler_clean_crontab");
    return 0;
}

int scheduler_reset_crontab(UNUSED const char* function_name,
                            amxc_var_t* args,
                            UNUSED amxc_var_t* ret) {
    amxc_string_t reset_cmd;
    int rv = -1;
    amxc_string_init(&reset_cmd, 0);

    when_null_trace(GET_ARG(args, "name"), exit, ERROR, "'name' Missing from Arguments");

    amxc_string_setf(&reset_cmd, "crontab -l | grep -v '%s' | crontab -", GET_CHAR(args, "name"));

    SAH_TRACEZ_INFO(ME, "reset_cmd: %s", amxc_string_get(&reset_cmd, 0));

    rv = system(amxc_string_get(&reset_cmd, 0));
exit:
    amxc_string_clean(&reset_cmd);
    return rv;
}

int scheduler_add_schedule_crontab(UNUSED const char* function_name,
                                   amxc_var_t* args,
                                   UNUSED amxc_var_t* ret) {
    SAH_TRACEZ_INFO(ME, "scheduler_add_schedule %s", function_name);
    int rv = 0;
    amxc_string_t start_cmd;
    amxc_string_t end_cmd;

    amxc_string_init(&start_cmd, 0);
    amxc_string_init(&end_cmd, 0);

    rv = check_arguments(args);
    when_failed_trace(rv, exit, ERROR, "Scheduler failed: missing arguments");

    amxc_string_setf(&start_cmd, "* *");
    amxc_string_setf(&end_cmd, "* *");

    build_cron_jobs(args, &start_cmd, &end_cmd);

    amxc_string_prependf(&start_cmd, "(crontab -l && echo \"");
    amxc_string_prependf(&end_cmd, "(crontab -l && echo \"");
    amxc_string_appendf(&start_cmd, "\") | crontab -");
    amxc_string_appendf(&end_cmd, "\") | crontab -");

    SAH_TRACEZ_INFO(ME, "cmd: %s", amxc_string_get(&start_cmd, 0));
    SAH_TRACEZ_INFO(ME, "cmd: %s", amxc_string_get(&end_cmd, 0));

    rv = system(amxc_string_get(&start_cmd, 0));
    rv += system(amxc_string_get(&end_cmd, 0));

exit:
    amxc_string_clean(&start_cmd);
    amxc_string_clean(&end_cmd);
    return rv;
}

int scheduler_remove_schedule_crontab(UNUSED const char* function_name,
                                      amxc_var_t* args,
                                      UNUSED amxc_var_t* ret) {
    SAH_TRACEZ_INFO(ME, "scheduler_remove_schedule %s", function_name);
    int rv = 0;
    amxc_string_t start_cmd;
    amxc_string_t end_cmd;

    amxc_string_init(&start_cmd, 0);
    amxc_string_init(&end_cmd, 0);

    rv = check_arguments(args);
    when_failed_trace(rv, exit, ERROR, "Scheduler failed: missing arguments");

    amxc_string_setf(&start_cmd, "\\* \\*");
    amxc_string_setf(&end_cmd, "\\* \\*");

    build_cron_jobs(args, &start_cmd, &end_cmd);

    amxc_string_prependf(&start_cmd, "crontab -l | grep -v \"");
    amxc_string_prependf(&end_cmd, "crontab -l | grep -v \"");
    amxc_string_appendf(&end_cmd, "\" | crontab -");
    amxc_string_appendf(&start_cmd, "\" | crontab -");

    SAH_TRACEZ_INFO(ME, "cmd: %s", amxc_string_get(&start_cmd, 0));
    SAH_TRACEZ_INFO(ME, "cmd: %s", amxc_string_get(&end_cmd, 0));

    rv = system(amxc_string_get(&start_cmd, 0));
    rv += system(amxc_string_get(&end_cmd, 0));

exit:
    amxc_string_clean(&start_cmd);
    amxc_string_clean(&end_cmd);
    return rv;
}

/**
 * @brief
 * Start and register functions for the uci module.
 *
 * @return AMXM_CONSTRUCTOR always return 0.
 */
static AMXM_CONSTRUCTOR scheduler_crontab_start(void) {
    amxm_module_t* mod = NULL;
    scheduler_crontab.so = amxm_so_get_current();
    amxm_module_register(&mod, scheduler_crontab.so, MOD_SCHEDULER_CTRL);
    amxm_module_add_function(mod, "scheduler-init", scheduler_init_crontab);
    amxm_module_add_function(mod, "scheduler-clean", scheduler_clean_crontab);
    amxm_module_add_function(mod, "scheduler-reset", scheduler_reset_crontab);
    amxm_module_add_function(mod, "scheduler-add-schedule", scheduler_add_schedule_crontab);
    amxm_module_add_function(mod, "scheduler-remove-schedule", scheduler_remove_schedule_crontab);
    return 0;
}

/**
 * @brief
 * Stop and clean the uci module.
 *
 * @return AMXM_DESTRUCTOR always return 0.
 */
static AMXM_DESTRUCTOR scheduler_crontab_stop(void) {
    scheduler_crontab.so = NULL;
    return 0;
}
