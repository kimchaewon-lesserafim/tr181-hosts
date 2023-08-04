/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2021 SoftAtHome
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
#include <stdarg.h>
#include <setjmp.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <cmocka.h>
#include "gmap/gmap_devices.h"
#include "gmap/gmap_device.h"
#include "hosts_manager.h"
#include "dm_hosts_accesscontrol.h"

#include "../common/mock.h"
#include "../common/common_functions.h"
#include "test_accesscontrol.h"

#include <amxm/amxm.h>

#define MOCK_TEST_ODL "mock_test.odl"
#define MOCK_HOSTS_ODL "mock_hosts_scheduler.odl"
#define HOSTS_DEFINITION_ODL "../../odl/hosts-manager-definitions.odl"
#define NETMODEL_TEST_ODL "../common/mock_netmodel_dm.odl"

static amxd_dm_t dm;
static amxo_parser_t parser;
static amxb_bus_ctx_t* bus_ctx = NULL;
static gmap_query_t query = {0};

// NOTE:
//  now() has been mocked and will return a time of 0, aka: Thursday January 1, 1970 at 00:00

int test_setup(UNUSED void** state) {
    amxd_object_t* root_obj = NULL;

    expect_string(__wrap_gmap_query_open_ext, expression, "lan and not self and physical");
    will_return(__wrap_gmap_query_open_ext, &query);

    mock_host_controller_expect_blockHost("80:E8:2C:2E:7D:01", "the_key", "wanblock", NULL, gmap_traverse_this);
    mock_host_controller_expect_blockHost("80:E8:2C:2E:00:02", "the_key", "wanblock", NULL, gmap_traverse_this);

    sahTraceOpen("test", TRACE_TYPE_STDERR);
    sahTraceSetLevel(TRACE_LEVEL_ERROR);
    sahTraceSetTimeFormat(TRACE_TIME_APP_SECONDS);

    assert_int_equal(amxd_dm_init(&dm), amxd_status_ok);
    assert_int_equal(amxo_parser_init(&parser), 0);

    assert_int_equal(test_register_dummy_be(), 0);

    root_obj = amxd_dm_get_root(&dm);
    assert_non_null(root_obj);

    resolver_add_all_functions(&parser);

    assert_int_equal(amxo_parser_parse_file(&parser, HOSTS_DEFINITION_ODL, root_obj), 0);
    assert_int_equal(amxo_parser_parse_file(&parser, MOCK_TEST_ODL, root_obj), 0);
    assert_int_equal(amxo_parser_parse_file(&parser, MOCK_HOSTS_ODL, root_obj), 0);
    assert_int_equal(amxo_parser_parse_file(&parser, NETMODEL_TEST_ODL, root_obj), 0);

    // Create dummy/fake bus connections
    assert_int_equal(amxb_connect(&bus_ctx, "dummy:/tmp/dummy.sock"), 0);
    amxo_connection_add(&parser, amxb_get_fd(bus_ctx), connection_read,
                        "dummy:/tmp/dummy.sock", AMXO_BUS, bus_ctx);

    // Register data model
    amxb_register(bus_ctx, &dm);
    will_return(__wrap_amxb_be_who_has, bus_ctx);

    assert_int_equal(_hosts_manager_main(AMXO_START, &dm, &parser), 0);

    test_handle_events();

    return 0;
}

int test_teardown(UNUSED void** state) {
    expect_value(__wrap_gmap_query_close, query, &query);
    amxo_resolver_import_close_all();
    assert_int_equal(_hosts_manager_main(AMXO_STOP, &dm, &parser), 0);
    amxd_dm_clean(&dm);
    amxo_parser_clean(&parser);
    test_unregister_dummy_be();
    sahTraceClose();

    bus_ctx = NULL;

    return 0;
}

void hosts_block_allow_success(void** state) {
    mock_host_controller_expect_blockHost("80:E8:2C:2E:00:01", "the_key", "wanblock", NULL, gmap_traverse_this);    // Block on request
    mock_host_controller_expect_allowHost("80:E8:2C:2E:00:01", "the_key", "wanblock", NULL, gmap_traverse_this);    // Allow on request
    mock_host_controller_expect_blockHost("80:E8:2C:2E:00:01", "the_key", "wanblock", NULL, gmap_traverse_this);    // Re block, as is decided by the schedule
    amxc_var_t host;
    amxc_var_init(&host);

    amxc_var_set_type(&host, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(cstring_t, &host, "PhysAddress", "80:E8:2C:2E:00:01");
    amxc_var_add_key(cstring_t, &host, "AccessPolicy", "Allow");

    assert_int_equal(_blockHost(NULL, NULL, &host, NULL), 0);   // Block request
    assert_int_equal(_allowHost(NULL, NULL, &host, NULL), 0);   // Allow request

    test_handle_events();
    amxc_var_clean(&host);
}

void host_test_callback_allow_block(void** state) {
    amxc_var_t args;
    amxc_var_t ret;
    amxc_var_init(&args);
    amxc_var_init(&ret);
    amxc_var_set_type(&args, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(cstring_t, &args, "PhysAddress", "80:E8:2C:2E:00:01");
    amxc_var_add_key(cstring_t, &args, "AccessPolicy", "Allow");
    amxc_var_add_key(uint32_t, &args, "ActiveScheduleCounter", 0);

    mock_host_controller_expect_allowHost("80:E8:2C:2E:00:01", "the_key", "wanblock", NULL, gmap_traverse_this); // Allow on request
    mock_host_controller_expect_blockHost("80:E8:2C:2E:00:01", "the_key", "wanblock", NULL, gmap_traverse_this); // Block on request

    assert_int_equal(amxm_execute_function(NULL, "host-scheduler", "ac-start-interval", &args, &ret), 0);        // Allow request
    assert_int_equal(amxm_execute_function(NULL, "host-scheduler", "ac-start-interval", &args, &ret), 0);        // Allow request, ignored as it's already active
    assert_int_equal(amxm_execute_function(NULL, "host-scheduler", "ac-end-interval", &args, &ret), 0);          // Block request, ignored as it's still active
    assert_int_equal(amxm_execute_function(NULL, "host-scheduler", "ac-end-interval", &args, &ret), 0);          // Block request

    test_handle_events();
    amxc_var_clean(&args);
    amxc_var_clean(&ret);
}

void hosts_ac_create_delete_accesscontrol(void** state) {
    mock_host_controller_expect_blockHost("80:E8:2C:2E:00:01", "the_key", "wanblock", NULL, gmap_traverse_this);

    amxc_var_t accesscontrol;
    amxc_var_t* accesspolicy = NULL;
    amxd_object_t* accesscontrol_obj = NULL;
    amxc_var_init(&accesscontrol);

    amxc_var_set_type(&accesscontrol, AMXC_VAR_ID_HTABLE);
//NO Parameters
    assert_int_not_equal(_scheduleAccessControl(NULL, NULL, &accesscontrol, NULL), 0);
    assert_int_not_equal(_removeAccessControl(NULL, NULL, &accesscontrol, NULL), 0);

//Incomplete Parameters
    amxc_var_add_key(cstring_t, &accesscontrol, "AccessPolicy", "Allow");
    assert_int_not_equal(_scheduleAccessControl(NULL, NULL, &accesscontrol, NULL), 0);
    amxc_var_add_key(bool, &accesscontrol, "Active", true);
    assert_int_not_equal(_scheduleAccessControl(NULL, NULL, &accesscontrol, NULL), 0);

    amxc_var_add_key(cstring_t, &accesscontrol, "PhysAddress", "80:E8:2C:2E:00:01");
//Non exsiting Accesscontrol
    assert_int_not_equal(_removeAccessControl(NULL, NULL, &accesscontrol, NULL), 0);

//Add Accesscontrol
    assert_int_equal(_scheduleAccessControl(NULL, NULL, &accesscontrol, NULL), 0);

    test_handle_events();

    accesscontrol_obj = amxd_dm_findf(&dm, "Hosts.AccessControl.[PhysAddress=='80:E8:2C:2E:00:01']");
    assert_non_null(accesscontrol_obj);
    assert_non_null(amxd_object_get_value(bool, accesscontrol_obj, "Enable", NULL));

// NOT allowed to change AccessPolicy
    accesspolicy = GET_ARG(&accesscontrol, "AccessPolicy");
    amxc_var_set(cstring_t, accesspolicy, "Deny");
    assert_int_not_equal(_scheduleAccessControl(NULL, NULL, &accesscontrol, NULL), 0);
    mock_host_controller_expect_allowHost("80:E8:2C:2E:00:01", "the_key", "wanblock", NULL, gmap_traverse_this);
    assert_int_equal(_removeAccessControl(NULL, NULL, &accesscontrol, NULL), 0);

    assert_null(amxd_dm_findf(&dm, "Hosts.AccessControl.[PhysAddress=='80:E8:2C:2E:00:01']"));

    test_handle_events();
// Add +  remove Accesscontrol with Deny
    assert_int_equal(_scheduleAccessControl(NULL, NULL, &accesscontrol, NULL), 0);
    assert_non_null(amxd_dm_findf(&dm, "Hosts.AccessControl.[PhysAddress=='80:E8:2C:2E:00:01']"));
    test_handle_events();
    mock_host_controller_expect_allowHost("80:E8:2C:2E:00:01", "the_key", "wanblock", NULL, gmap_traverse_this);
    assert_int_equal(_removeAccessControl(NULL, NULL, &accesscontrol, NULL), 0);
    test_handle_events();
    assert_int_equal(_scheduleAccessControl(NULL, NULL, &accesscontrol, NULL), 0);

    amxc_var_clean(&accesscontrol);

}

void hosts_ac_create_delete_schedules(void** state) {
    mock_host_controller_expect_blockHost("15:E8:2C:2E:7D:06", "the_key", "wanblock", NULL, gmap_traverse_this);

    amxc_var_t schedule;
    amxc_var_t schedule2;
    amxc_var_t accesscontrol;
    amxc_var_t* data = NULL;
    amxc_var_init(&schedule);
    amxc_var_init(&schedule2);
    amxc_var_init(&accesscontrol);

    amxc_var_set_type(&schedule, AMXC_VAR_ID_HTABLE);
    amxc_var_set_type(&schedule2, AMXC_VAR_ID_HTABLE);
    amxc_var_set_type(&accesscontrol, AMXC_VAR_ID_HTABLE);
// EMPTY args
    assert_int_not_equal(_addscheduleAccessControl(NULL, NULL, &schedule, NULL), 0);
    assert_int_not_equal(_removeScheduleAccessControl(NULL, NULL, &schedule, NULL), 0);

// INCOMPLETE
    amxc_var_add_key(cstring_t, &schedule, "AccessPolicy", "Allow");
    assert_int_not_equal(_addscheduleAccessControl(NULL, NULL, &schedule, NULL), 0);
    amxc_var_add_key(bool, &schedule, "Active", true);
    assert_int_not_equal(_addscheduleAccessControl(NULL, NULL, &schedule, NULL), 0);
    amxc_var_add_key(cstring_t, &schedule, "Day", "Friday");
    assert_int_not_equal(_addscheduleAccessControl(NULL, NULL, &schedule, NULL), 0);
    amxc_var_add_key(int32_t, &schedule, "Duration", 3360);
    assert_int_not_equal(_addscheduleAccessControl(NULL, NULL, &schedule, NULL), 0);
    amxc_var_add_key(cstring_t, &schedule, "HostName", "DUMMY NAME");
    assert_int_not_equal(_addscheduleAccessControl(NULL, NULL, &schedule, NULL), 0);
    amxc_var_add_key(cstring_t, &schedule, "StartTime", "22:59");
    assert_int_not_equal(_addscheduleAccessControl(NULL, NULL, &schedule, NULL), 0);
    amxc_var_add_key(cstring_t, &schedule, "PhysAddress", "15:E8:2C:2E:7D:06");
// non existing
    assert_int_not_equal(_removeScheduleAccessControl(NULL, NULL, &schedule, NULL), 0);
//Can Add schedule
    assert_int_equal(_addscheduleAccessControl(NULL, NULL, &schedule, NULL), 0);

    test_handle_events();

//Can remove schedule
    mock_host_controller_expect_allowHost("15:E8:2C:2E:7D:06", "the_key", "wanblock", NULL, gmap_traverse_this);
    assert_int_equal(_removeScheduleAccessControl(NULL, NULL, &schedule, NULL), 0);

    test_handle_events();
// Duplicate
    assert_int_equal(_addscheduleAccessControl(NULL, NULL, &schedule, NULL), 0);
    assert_int_equal(_addscheduleAccessControl(NULL, NULL, &schedule, NULL), 0);

//Remove with wrong data
    data = GET_ARG(&schedule, "PhysAddress");
    amxc_var_set(cstring_t, data, "Dummy");
    assert_int_not_equal(_removeScheduleAccessControl(NULL, NULL, &schedule, NULL), 0);
    amxc_var_set(cstring_t, data, "15:E8:2C:2E:7D:06");
    data = GET_ARG(&schedule, "Day");
    amxc_var_set(cstring_t, data, "Dummy");
    assert_int_not_equal(_removeScheduleAccessControl(NULL, NULL, &schedule, NULL), 0);
    amxc_var_set(cstring_t, data, "Friday");
    data = GET_ARG(&schedule, "StartTime");
    amxc_var_set(cstring_t, data, "12:00");
    assert_int_not_equal(_removeScheduleAccessControl(NULL, NULL, &schedule, NULL), 0);
    amxc_var_set(cstring_t, data, "23:15");
    data = GET_ARG(&schedule, "Duration");
    amxc_var_set(int32_t, data, 3720);
    assert_int_not_equal(_removeScheduleAccessControl(NULL, NULL, &schedule, NULL), 0);

//Schedule can be removed with entire accesscontroll
    mock_host_controller_expect_allowHost("15:E8:2C:2E:7D:06", "the_key", "wanblock", NULL, gmap_traverse_this);
    assert_int_equal(_removeAccessControl(NULL, NULL, &schedule, NULL), 0);

//Duration going to next day
    assert_int_not_equal(_addscheduleAccessControl(NULL, NULL, &schedule, NULL), 0);

    test_handle_events();

// Add shcedule with Deny set
    mock_host_controller_expect_blockHost("15:E8:2C:2E:7D:06", "the_key", "wanblock", NULL, gmap_traverse_this);

    amxc_var_add_key(cstring_t, &schedule2, "AccessPolicy", "Deny");
    amxc_var_add_key(bool, &schedule2, "Active", true);
    amxc_var_add_key(cstring_t, &schedule2, "Day", "Friday");
    amxc_var_add_key(int32_t, &schedule2, "Duration", 3360);
    amxc_var_add_key(cstring_t, &schedule2, "HostName", "DUMMY NAME 2");
    amxc_var_add_key(cstring_t, &schedule2, "StartTime", "22:59");
    amxc_var_add_key(cstring_t, &schedule2, "PhysAddress", "15:E8:2C:2E:7D:06");
    assert_int_equal(_addscheduleAccessControl(NULL, NULL, &schedule2, NULL), 0);

    test_handle_events();

// Remove the schedule that was set with Deny, check the address is allowed again
    amxc_var_add_key(cstring_t, &accesscontrol, "AccessPolicy", "Deny");
    amxc_var_add_key(bool, &accesscontrol, "Active", true);

    amxc_var_add_key(cstring_t, &accesscontrol, "PhysAddress", "15:E8:2C:2E:7D:06");
    mock_host_controller_expect_allowHost("15:E8:2C:2E:7D:06", "the_key", "wanblock", NULL, gmap_traverse_this);
    assert_int_equal(_removeAccessControl(NULL, NULL, &accesscontrol, NULL), 0);

    test_handle_events();

    amxc_var_clean(&accesscontrol);
    amxc_var_clean(&schedule2);
    amxc_var_clean(&schedule);
}

void hosts_ac_transactions(void** state) {
    mock_host_controller_expect_blockHost("15:00:20:0E:7D:06", "the_key", "wanblock", NULL, gmap_traverse_this);    // Requesting AccessPolicy to be "Deny" will disable access completely

    amxd_trans_t ac_trans;
    amxd_trans_init(&ac_trans);
    amxd_trans_t schedule_trans;
    amxd_trans_init(&schedule_trans);

    amxd_trans_select_pathf(&ac_trans, "Hosts.AccessControl.3.");
    amxd_trans_set_attr(&ac_trans, amxd_tattr_change_ro, true);
    amxd_trans_set_value(bool, &ac_trans, "Enable", true);
    amxd_trans_set_value(cstring_t, &ac_trans, "AccessPolicy", "Deny");
    amxd_trans_set_value(cstring_t, &ac_trans, "PhysAddress", "15:00:20:0E:7D:06");
    amxd_trans_apply(&ac_trans, &dm);

    amxd_trans_select_pathf(&schedule_trans, "Hosts.AccessControl.2.Schedule.2.");
    amxd_trans_set_attr(&schedule_trans, amxd_tattr_change_ro, true);
    amxd_trans_set_value(bool, &schedule_trans, "Enable", true);
    amxd_trans_set_value(cstring_t, &schedule_trans, "Day", "Wednesday");
    amxd_trans_set_value(cstring_t, &schedule_trans, "StartTime", "15:00");
    amxd_trans_set_value(int32_t, &schedule_trans, "Duration", 7200);
    amxd_trans_apply(&schedule_trans, &dm);

    amxd_trans_clean(&ac_trans);
    amxd_trans_clean(&schedule_trans);

    test_handle_events();
}

void hosts_ac_change_mac(void** state) {
    amxd_trans_t ac_trans;
    amxd_trans_init(&ac_trans);

    mock_host_controller_expect_allowHost("80:E8:2C:2E:7D:01", "the_key", "wanblock", NULL, gmap_traverse_this);
    mock_host_controller_expect_blockHost("6C:02:E0:0C:20:E3", "the_key", "wanblock", NULL, gmap_traverse_this);

    amxd_trans_select_pathf(&ac_trans, "Hosts.AccessControl.1.");
    amxd_trans_set_attr(&ac_trans, amxd_tattr_change_ro, true);
    amxd_trans_set_value(cstring_t, &ac_trans, "PhysAddress", "6C:02:E0:0C:20:E3");
    amxd_trans_apply(&ac_trans, &dm);

    amxd_trans_clean(&ac_trans);

    test_handle_events();
}

void hosts_ac_deny_address(void** state) {

    mock_host_controller_expect_allowHost("80:E8:2C:2E:00:02", "the_key", "wanblock", NULL, gmap_traverse_this);    // Selecting a schedule that is active at unix epoch of 0 ensures the schedule is actuve during the next step

    amxd_trans_t schedule_trans;
    amxd_trans_init(&schedule_trans);
    amxd_trans_t ac_trans;
    amxd_trans_init(&ac_trans);

    amxd_trans_select_pathf(&schedule_trans, "Hosts.AccessControl.2.Schedule.1.");
    amxd_trans_set_attr(&schedule_trans, amxd_tattr_change_ro, true);
    amxd_trans_set_value(bool, &schedule_trans, "Enable", true);
    amxd_trans_set_value(cstring_t, &schedule_trans, "Day", "Thursday");
    amxd_trans_set_value(cstring_t, &schedule_trans, "StartTime", "00:00");
    amxd_trans_set_value(int32_t, &schedule_trans, "Duration", 600);
    amxd_trans_apply(&schedule_trans, &dm);

    amxd_trans_clean(&schedule_trans);

    test_handle_events();

// -----

    mock_host_controller_expect_blockHost("80:E8:2C:2E:00:02", "the_key", "wanblock", NULL, gmap_traverse_this);    // Requesting AccessPolicy to be "Deny" will disable access completely

    amxd_trans_select_pathf(&ac_trans, "Hosts.AccessControl.2.");
    amxd_trans_set_attr(&ac_trans, amxd_tattr_change_ro, true);
    amxd_trans_set_value(bool, &ac_trans, "Enable", true);
    amxd_trans_set_value(cstring_t, &ac_trans, "AccessPolicy", "Deny");
    amxd_trans_apply(&ac_trans, &dm);

    amxd_trans_clean(&ac_trans);

    test_handle_events();
}

void mock_gmap_expect_setTag(const char* the_key, const char* the_tags, const char* the_expression, gmap_traverse_mode_t the_mode) {
    expect_string(__wrap_gmap_device_setTag, key, the_key);
    expect_string(__wrap_gmap_device_setTag, tags, the_tags);
    expect_value(__wrap_gmap_device_setTag, expression, the_expression);
    expect_value(__wrap_gmap_device_setTag, mode, the_mode);
}

void mock_gmap_expect_clearTag(const char* the_key, const char* the_tags, const char* the_expression, gmap_traverse_mode_t the_mode) {
    expect_string(__wrap_gmap_device_clearTag, key, the_key);
    expect_string(__wrap_gmap_device_clearTag, tags, the_tags);
    expect_value(__wrap_gmap_device_clearTag, expression, the_expression);
    expect_value(__wrap_gmap_device_clearTag, mode, the_mode);
}

void mock_gmap_expect_findByMac(const char* the_mac, const char* the_key) {
    assert_non_null(the_mac);
    expect_check(__wrap_gmap_devices_findByMac, mac, test_util_equals_ignorecase, the_mac);
    will_return(__wrap_gmap_devices_findByMac, the_key ? strdup(the_key) : NULL);
}

int test_util_equals_ignorecase(LargestIntegralType fun_arg_untyped,
                                LargestIntegralType expected_value_untyped) {
    const char* actual_value = (void*) fun_arg_untyped;
    const char* expected_value = (void*) expected_value_untyped;

    if((actual_value == NULL) && (expected_value == NULL)) {
        return 1;
    }

    if(0 != strcasecmp(actual_value, expected_value)) {
        printf("%s: expected '%s' but got '%s'\n",
               __FUNCTION__, expected_value, actual_value);
        return 0;
    }

    return 1;
}

void mock_host_controller_expect_blockHost(const char* mac, const char* key, const char* tags, const char* expression, gmap_traverse_mode_t mode) {
    mock_gmap_expect_findByMac(mac, key);
    mock_gmap_expect_setTag(key, tags, expression, mode);
}

void mock_host_controller_expect_allowHost(const char* mac, const char* key, const char* tags, const char* expression, gmap_traverse_mode_t mode) {
    mock_gmap_expect_findByMac(mac, key);
    mock_gmap_expect_clearTag(key, tags, expression, mode);
}
