/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2023 SoftAtHome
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

#include "mod_scheduler_amxp.h"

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

#include <amxp/amxp_scheduler.h>

#define ME "scheduler-amxp"
#define MOD_HOST_SCHEDULER "host-scheduler"

typedef struct daytime {
    int day;
    int hour;
    int minute;
} daytime_t;

static amxp_scheduler_t scheduler;
static amxc_var_t* argument_holder = NULL;


static void callback_enable_disable_address(const char* const sig_name,
                                            const amxc_var_t* const data,
                                            void* const priv) {
    const char* id = GET_CHAR(data, "id");
    amxc_var_t* address = NULL;
    char start_string[256];
    amxc_var_t* var_priv = priv;
    amxc_var_t ret;

    amxc_var_init(&ret);

    snprintf(start_string, sizeof(start_string), "start:%s", id);
    address = GET_ARG(var_priv, "PhysAddress");

    SAH_TRACEZ_INFO(ME, "Callback called with id: %s  for address: %s\n", id, amxc_var_constcast(cstring_t, address));

    if(strcmp(start_string, sig_name) == 0) {
        amxm_execute_function(NULL, MOD_HOST_SCHEDULER, "ac-start-interval", var_priv, &ret);
    } else {
        amxm_execute_function(NULL, MOD_HOST_SCHEDULER, "ac-end-interval", var_priv, &ret);
    }

    amxc_var_clean(&ret);
}

static int check_arguments(amxc_var_t* args) {
    int rv = -1;
    when_null_trace(GET_ARG(args, "Day"), exit, ERROR, "'Day' Missing from Arguments");
    when_str_empty_trace(GET_CHAR(args, "StartTime"), exit, ERROR, "'StartTime' Missing or empty");
    when_null_trace(GET_ARG(args, "Duration"), exit, ERROR, "'Duration' Missing from Arguments");
    rv = 0;
exit:
    return rv;
}

int scheduler_init_amxp(UNUSED const char* function_name,
                        UNUSED amxc_var_t* args,
                        UNUSED amxc_var_t* ret) {
    int rv = -1;

    if(argument_holder == NULL) {
        rv = amxp_scheduler_init(&scheduler);
        rv |= amxp_scheduler_use_local_time(&scheduler, true);

        amxc_var_new(&argument_holder);
        amxc_var_set_type(argument_holder, AMXC_VAR_ID_HTABLE);
    }

    SAH_TRACEZ_INFO(ME, "scheduler_init_amxp");

    return rv;
}

int scheduler_clean_amxp(UNUSED const char* function_name,
                         UNUSED amxc_var_t* args,
                         UNUSED amxc_var_t* ret) {
    amxp_scheduler_clean(&scheduler);

    amxc_var_delete(&argument_holder);

    SAH_TRACEZ_INFO(ME, "scheduler_clean_amxp");
    return 0;
}

int scheduler_reset_amxp(UNUSED const char* function_name,
                         amxc_var_t* args,
                         UNUSED amxc_var_t* ret) {
    int rv = 1;

    when_str_empty_trace(GET_CHAR(args, "Alias"), exit, ERROR, "'Alias' Missing from Arguments when resetting schedule");

    rv = amxp_scheduler_remove_item(&scheduler, GET_CHAR(args, "Alias"));

exit:
    return rv;
}

int scheduler_add_schedule_amxp(UNUSED const char* function_name,
                                amxc_var_t* args,
                                UNUSED amxc_var_t* ret) {
    int rv = 0;
    amxc_var_t* args_copy = NULL;

    when_str_empty_trace(GET_CHAR(args, "Alias"), exit, ERROR, "'Alias' Missing from Arguments when adding schedule");
    rv = check_arguments(args);
    when_failed_trace(rv, exit, ERROR, "Scheduler failed: missing arguments");

    args_copy = amxc_var_get_key(argument_holder, GET_CHAR(args, "Alias"), AMXC_VAR_FLAG_DEFAULT);
    if(args_copy == NULL) {
        args_copy = amxc_var_add_key(amxc_htable_t, argument_holder, GET_CHAR(args, "Alias"), NULL);
        amxc_var_copy(args_copy, args);
        amxc_var_add_key(int32_t, args_copy, "ActiveScheduleCounter", 0);
    } else {
        amxc_var_set_key(argument_holder, GET_CHAR(args, "Alias"), args, AMXC_VAR_FLAG_COPY);
    }

    rv = amxp_scheduler_set_weekly_item(&scheduler,
                                        GET_CHAR(args, "Alias"),
                                        GET_CHAR(args, "StartTime"),
                                        GET_CHAR(args, "Day"),
                                        GET_UINT32(args, "Duration"));

    rv |= amxp_scheduler_connect(&scheduler, GET_CHAR(args, "Alias"), callback_enable_disable_address, args_copy);

exit:
    return rv;
}

int scheduler_remove_schedule_amxp(UNUSED const char* function_name,
                                   amxc_var_t* args,
                                   UNUSED amxc_var_t* ret) {
    int rv = 0;
    amxc_var_t* args_copy = NULL;

    when_str_empty_trace(GET_CHAR(args, "Alias"), exit, ERROR, "'Alias' Missing from Arguments when removing schedule");

    rv = amxp_scheduler_remove_item(&scheduler, GET_CHAR(args, "Alias"));

    args_copy = amxc_var_get_key(argument_holder, GET_CHAR(args, "Alias"), AMXC_VAR_FLAG_DEFAULT);
    amxc_var_delete(&args_copy);

exit:
    return rv;
}

/**
 * @brief
 * Start and register functions for the uci module.
 *
 * @return AMXM_CONSTRUCTOR always return 0.
 */
static AMXM_CONSTRUCTOR scheduler_amxp_start(void) {
    amxm_module_t* mod = NULL;
    amxm_shared_object_t* so = amxm_so_get_current();
    amxm_module_register(&mod, so, MOD_SCHEDULER_CTRL);
    amxm_module_add_function(mod, "scheduler-init", scheduler_init_amxp);
    amxm_module_add_function(mod, "scheduler-clean", scheduler_clean_amxp);
    amxm_module_add_function(mod, "scheduler-reset", scheduler_reset_amxp);
    amxm_module_add_function(mod, "scheduler-add-schedule", scheduler_add_schedule_amxp);
    amxm_module_add_function(mod, "scheduler-remove-schedule", scheduler_remove_schedule_amxp);
    return 0;
}
