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
#include <cmocka.h>
#include "hosts_manager.h"
#include "hosts_sync.h"
#include <stdio.h>

#include "../common/test-setup.h"
#include "test_start_stop.h"

static gmap_query_t query = {0};

void hosts_manager_init_success(void** state) {
    amxb_bus_ctx_t* bus_ctx = get_dummy_bus_ctx();
    assert_ptr_not_equal(bus_ctx, NULL);
    will_return(__wrap_amxb_be_who_has, bus_ctx);
    gmap_query_t query = {0};

    expect_string(__wrap_gmap_query_open_ext, expression, "lan and not self and physical");
    will_return(__wrap_gmap_query_open_ext, &query);

    expect_value(__wrap_gmap_query_close, query, &query);

    amxd_dm_t* dm = get_dummy_dm();
    amxo_parser_t* parser = get_dummy_parser();

    assert_int_equal(_hosts_manager_main(AMXO_START, dm, parser), 0);
    assert_ptr_equal(hosts_manager_get_dm(), dm);
    assert_int_equal(_hosts_manager_main(AMXO_STOP, dm, parser), 0);
}

void hosts_manager_init_failure(void** state) {

    amxb_bus_ctx_t* bus_ctx = get_dummy_bus_ctx();
    assert_ptr_not_equal(bus_ctx, NULL);
    will_return(__wrap_amxb_be_who_has, NULL);
    gmap_query_t query = {0};
    amxc_var_t* device = NULL;

    amxd_object_t* interface = NULL;

    amxd_dm_t* dm = get_dummy_dm();
    amxo_parser_t* parser = get_dummy_parser();

    assert_int_equal(_hosts_manager_main(AMXO_START, dm, parser), -1);

    will_return(__wrap_amxb_be_who_has, bus_ctx);
    expect_string(__wrap_gmap_query_open_ext, expression, "lan and not self and physical");
    will_return(__wrap_gmap_query_open_ext, NULL);

    assert_int_equal(_hosts_manager_main(AMXO_START, dm, parser), -1);

}

void hosts_manager_add_remove_success(void** state) {

    amxb_bus_ctx_t* bus_ctx = get_dummy_bus_ctx();
    assert_ptr_not_equal(bus_ctx, NULL);
    will_return(__wrap_amxb_be_who_has, bus_ctx);
    gmap_query_t query = {0};
    amxc_var_t* device = NULL;

    amxd_object_t* interface = NULL;
    expect_string(__wrap_gmap_query_open_ext, expression, "lan and not self and physical");
    will_return(__wrap_gmap_query_open_ext, &query);

    expect_value(__wrap_gmap_query_close, query, &query);

    amxd_dm_t* dm = get_dummy_dm();
    amxo_parser_t* parser = get_dummy_parser();


    assert_int_equal(_hosts_manager_main(AMXO_START, dm, parser), 0);

    assert_int_equal(hosts_query_cb("ID-c434b692-66e3-42a8-8c03-5e99a7099d13", gmap_query_expression_start_matching), 0);
    assert_int_equal(hosts_query_cb("ID-c434b692-66e3-42a8-8c03-5e99a7099d13", gmap_query_expression_stop_matching), 0);

    assert_int_equal(_hosts_manager_main(AMXO_STOP, dm, parser), 0);

}

void hosts_manager_add_remove_failure(void** state) {

    amxb_bus_ctx_t* bus_ctx = get_dummy_bus_ctx();
    assert_ptr_not_equal(bus_ctx, NULL);
    will_return(__wrap_amxb_be_who_has, bus_ctx);
    gmap_query_t query = {0};
    amxc_var_t* device = NULL;
    amxd_object_t* interface = NULL;

    expect_string(__wrap_gmap_query_open_ext, expression, "lan and not self and physical");
    will_return(__wrap_gmap_query_open_ext, &query);

    expect_value(__wrap_gmap_query_close, query, &query);

    amxd_dm_t* dm = get_dummy_dm();
    amxo_parser_t* parser = get_dummy_parser();

    assert_int_equal(_hosts_manager_main(AMXO_START, dm, parser), 0);

    assert_int_equal(hosts_query_cb("ID-is-not-there", gmap_query_expression_start_matching), -1);
    assert_int_equal(hosts_query_cb("ID-is-not-there", gmap_query_expression_stop_matching), -1);

    assert_int_equal(_hosts_manager_main(AMXO_STOP, dm, parser), 0);

}
