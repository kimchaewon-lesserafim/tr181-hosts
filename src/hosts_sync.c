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

#include "hosts_manager.h"
#include "hosts_sync.h"

#include <gmap/gmap.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define ME "hosts-sync"

typedef struct hosts_sync_info {
    amxc_string_t* path;
    int host_index;
    amxs_sync_ctx_t* ctx;
    amxc_llist_it_t it;
} hosts_sync_info_t;


typedef struct _hosts_gmap_handles {
    amxd_dm_t* hosts_dm;            /** the gmap_eth_dev data model object */
    amxo_parser_t* parser;          /** the odl parser */
    amxb_bus_ctx_t* ctx;
} _hosts_gmap_handles_t;

static _hosts_gmap_handles_t hosts_gmap_handles;
static amxc_llist_t sync_info;
static gmap_query_t* query = NULL;

/**
 *  Get the corresponding sync information entry for the object
 */
static hosts_sync_info_t* hosts_get_sync_info(const cstring_t path) {
    hosts_sync_info_t* retv = NULL;
    hosts_sync_info_t* current = NULL;

    amxc_llist_for_each(it, &sync_info) {
        current = amxc_container_of(it, hosts_sync_info_t, it);
        if(strncmp(amxc_string_get(current->path, 0), path, strlen(path)) == 0) {
            retv = current;
        }
    }
    return retv;
}

static int hosts_delete_object(int index) {
    amxd_trans_t trans;
    int rv = 0;

    amxd_trans_init(&trans);
    amxd_trans_select_pathf(&trans, "Hosts.Host.");
    amxd_trans_del_inst(&trans, index, NULL);
    amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);

    rv = amxd_trans_apply(&trans, hosts_gmap_handles.hosts_dm);
    when_failed_trace(rv, exit, ERROR, "Problem applying data model transaction - %i", rv);

exit:
    amxd_trans_clean(&trans);
    return rv;
}

static int hosts_create_object(amxc_string_t* aliaspath) {
    int rv = 0;
    int host_index = 0;
    amxd_trans_t trans;
    amxc_string_t search;
    amxd_object_t* hostobject = NULL;

    amxc_string_init(&search, 0);
    amxd_trans_init(&trans);

    amxd_trans_select_pathf(&trans, "Hosts.Host.");
    amxd_trans_add_inst(&trans, 0, NULL);
    amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);
    amxd_trans_set_value(cstring_t, &trans, "DeviceReference", amxc_string_get(aliaspath, 0));

    rv = amxd_trans_apply(&trans, hosts_gmap_handles.hosts_dm);
    when_failed_trace(rv, exit, ERROR, "Problem applying data model transaction - %i", rv);

    amxc_string_setf(&search, "Hosts.Host.[DeviceReference=='%s']", amxc_string_get(aliaspath, 0));
    hostobject = amxd_dm_findf(hosts_gmap_handles.hosts_dm, "%s", amxc_string_get(&search, 0));
    when_null_trace(hostobject, exit, ERROR, "Problem amxd_dm_findf ");

    host_index = amxd_object_get_index(hostobject);

exit:
    amxd_trans_clean(&trans);
    amxc_string_clean(&search);
    return host_index;
}

static void delete_item(amxc_llist_it_t* it) {
    hosts_sync_info_t* info = amxc_llist_it_get_data(it, hosts_sync_info_t, it);
    if(info != NULL) {
        amxs_sync_ctx_stop_sync(info->ctx);
        amxs_sync_ctx_delete(&info->ctx);
        amxc_string_delete(&info->path);
        hosts_delete_object(info->host_index);
        free(info);
        SAH_TRACEZ_INFO(ME, "Removed a Host");
    }
}

static amxs_status_t sync_param_action_cb (UNUSED const amxs_sync_entry_t* entry, UNUSED amxs_sync_direction_t direction, amxc_var_t* data, UNUSED void* priv) {
    amxd_trans_t trans;
    amxs_status_t status = amxs_status_unknown_error;
    int rv = 0;

    const cstring_t path = GET_CHAR(data, "path");
    amxc_var_t* params = amxc_var_get_first(GET_ARG(data, "parameters"));

    when_null(path, exit);
    when_null(params, exit);

    amxd_trans_init(&trans);
    amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);
    amxd_trans_select_pathf(&trans, "%s", path);
    amxd_trans_set_param(&trans, amxc_var_key(params), params);

    rv = amxd_trans_apply(&trans, hosts_gmap_handles.hosts_dm);
    when_failed_trace(rv, exit, ERROR, "Problem applying data model transaction - %i", rv);
    status = amxs_status_ok;
exit:
    amxd_trans_clean(&trans);
    return status;
}

static amxs_status_t sync_param_action_cb_active (UNUSED const amxs_sync_entry_t* entry, UNUSED amxs_sync_direction_t direction, amxc_var_t* data, UNUSED void* priv) {
    amxd_trans_t trans;
    amxs_status_t status = amxs_status_unknown_error;
    int rv = 0;
    amxc_ts_t now;
    amxc_ts_now(&now);

    const cstring_t path = GET_CHAR(data, "path");
    amxc_var_t* params = amxc_var_get_first(GET_ARG(data, "parameters"));

    when_null(path, exit);
    when_null(params, exit);

    amxd_trans_init(&trans);
    amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);
    amxd_trans_select_pathf(&trans, "%s", path);
    amxd_trans_set_param(&trans, amxc_var_key(params), params);
    amxd_trans_set_value(amxc_ts_t, &trans, "ActiveLastChange", &now);

    rv = amxd_trans_apply(&trans, hosts_gmap_handles.hosts_dm);
    when_failed_trace(rv, exit, ERROR, "Problem applying data model transaction - %i", rv);
    status = amxs_status_ok;

exit:
    amxd_trans_clean(&trans);
    return status;
}

static amxs_status_t sync_param_action_cb_layer1 (UNUSED const amxs_sync_entry_t* entry, UNUSED amxs_sync_direction_t direction, amxc_var_t* data, UNUSED void* priv) {
    amxd_trans_t trans;
    amxs_status_t status = amxs_status_unknown_error;
    amxc_var_t* params = NULL;
    amxc_var_t Interface;
    amxc_string_t path;
    amxc_string_t InterfacePath;
    amxc_llist_t words;
    cstring_t IntfAlias = NULL;
    const cstring_t type = NULL;
    int rv = 0;

    params = amxc_var_get_first(GET_ARG(data, "parameters"));
    when_null(params, exit);

    IntfAlias = amxc_var_dyncast(cstring_t, params);

    amxc_string_init(&path, 0);
    amxc_string_init(&InterfacePath, 0);
    amxc_var_init(&Interface);
    amxc_llist_init(&words);

    amxc_string_setf(&path, "NetModel.Intf.[Alias==\"%s\"].InterfacePath", IntfAlias);
    amxb_get(hosts_gmap_handles.ctx, amxc_string_get(&path, 0), 0, &Interface, 1);

    amxc_string_set(&InterfacePath, GETP_CHAR(&Interface, "0.0.InterfacePath"));
    amxc_string_split_to_llist(&InterfacePath, &words, '.');
    type = amxc_string_get_text_from_llist(&words, 1);

    amxd_trans_init(&trans);
    amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);
    amxd_trans_select_pathf(&trans, "%s", GET_CHAR(data, "path"));
    amxd_trans_set_cstring_t(&trans, amxc_var_key(params), amxc_string_get(&InterfacePath, 0));
    amxd_trans_set_cstring_t(&trans, "InterfaceType", type);

    rv = amxd_trans_apply(&trans, hosts_gmap_handles.hosts_dm);
    when_failed_trace(rv, exit, ERROR, "Problem applying data model transaction - %i", rv);
    status = amxs_status_ok;

exit:
    amxc_string_clean(&path);
    amxc_string_clean(&InterfacePath);
    amxc_llist_clean(&words, amxc_string_list_it_free);
    amxc_var_clean(&Interface);
    amxd_trans_clean(&trans);

    free(IntfAlias);
    return status;
}

static void hosts_query_callback(UNUSED gmap_query_t* lquery, const cstring_t key, UNUSED amxc_var_t* device, gmap_query_action_t action) {
    hosts_query_cb(key, action);
    return;
}

static int hosts_get_device_index(amxc_string_t* aliaspath) {
    int index = 0;
    amxc_var_t* object_var = NULL;
    amxc_var_t result;

    amxc_var_init(&result);
    amxb_describe(hosts_gmap_handles.ctx, amxc_string_get(aliaspath, 0), AMXB_FLAG_OBJECTS, &result, 1);

    object_var = GETI_ARG(&result, 0);
    when_null_trace(object_var, exit, ERROR, "Problem exporting Device Variant %s", amxc_string_get(aliaspath, 0));
    index = GET_INT32(object_var, "index");
exit:
    amxc_var_clean(&result);
    return index;
}

static void hosts_set_sync_parameters(amxs_sync_ctx_t* ctx) {
    amxs_sync_ctx_add_new_param(ctx, "PhysAddress", "PhysAddress", AMXS_SYNC_DEFAULT, amxs_sync_param_copy_trans_cb, sync_param_action_cb, NULL);
    amxs_sync_ctx_add_new_param(ctx, "Active", "Active", AMXS_SYNC_DEFAULT, amxs_sync_param_copy_trans_cb, sync_param_action_cb_active, NULL);
    amxs_sync_ctx_add_new_param(ctx, "InterfaceName", "Layer1Interface", AMXS_SYNC_DEFAULT, amxs_sync_param_copy_trans_cb, sync_param_action_cb_layer1, NULL);
}

int hosts_sync_init(amxd_dm_t* dm, amxo_parser_t* parser) {
    int rv = -1;
    hosts_gmap_handles.ctx = NULL;

    hosts_gmap_handles.hosts_dm = dm;
    hosts_gmap_handles.parser = parser;

    hosts_gmap_handles.ctx = amxb_be_who_has("Devices.Device");
    when_null_trace(hosts_gmap_handles.ctx, exit, ERROR, "gMap data model not found 'Devices.Device' - is gmap-server running?");

    gmap_client_init(hosts_gmap_handles.ctx);

    query = gmap_query_open_ext("lan and not self and physical", "Hosts", hosts_query_callback, NULL);
    when_null_trace(query, exit, ERROR, "Failed to open Gmap query Hosts");

    rv = amxc_llist_init(&sync_info);
    when_failed_trace(rv, exit, ERROR, "Problem Initializing Hosts sync_info - %i", rv);

exit:
    return rv;
}

int hosts_sync_cleanup(void) {
    gmap_query_close(query);
    amxc_llist_clean(&sync_info, delete_item);
    return 0;
}

int hosts_query_cb(const cstring_t key, gmap_query_action_t action) {
    int rv = 0;
    amxc_string_t aliaspath;

    amxc_string_init(&aliaspath, 0);
    amxc_string_setf(&aliaspath, "Devices.Device.%s.", key);

    if(action == gmap_query_expression_start_matching) {
        rv = hosts_setup_object_sync(amxc_string_get(&aliaspath, 0));
        when_failed_trace(rv, exit, ERROR, "Problem Setting up object sync  - %i", rv);
    } else if(action == gmap_query_expression_stop_matching) {
        rv = hosts_destroy_object_sync(amxc_string_get(&aliaspath, 0));
        when_failed_trace(rv, exit, ERROR, "Problem removing object sync  - %i", rv);
    }
exit:
    amxc_string_clean(&aliaspath);
    return rv;
}

int hosts_setup_object_sync(const cstring_t path) {
    int rv = -1;
    int host_index = 0;
    int index = 0;
    amxc_string_t indexpath;
    amxc_string_t hostindexpath;
    amxs_sync_ctx_t* ctx = NULL;
    amxc_string_t* aliaspath = NULL;
    hosts_sync_info_t* info = NULL;

    amxc_string_init(&indexpath, 0);
    amxc_string_init(&hostindexpath, 0);

    info = (hosts_sync_info_t*) calloc(1, sizeof(hosts_sync_info_t));
    when_null_trace(info, exit, ERROR, "Calloc hosts_sync_info_t failed");

    amxc_string_new(&aliaspath, 0);
    when_null_trace(aliaspath, clean, ERROR, "Problem creating String");

    amxc_string_setf(aliaspath, "%s", path);
    index = hosts_get_device_index(aliaspath);
    when_false_trace((index != 0), clean, ERROR, "Problem hosts_get_device_index - Index: %i", index);
    host_index = hosts_create_object(aliaspath);
    when_false_trace((host_index != 0), clean, ERROR, "Problem hosts_create_object - Host Index: %i", host_index);

    amxc_string_setf(&indexpath, "Devices.Device.%i.", index);
    amxc_string_setf(&hostindexpath, "Hosts.Host.%i.", host_index);

    amxs_sync_ctx_new(&ctx, amxc_string_get(&indexpath, 0), amxc_string_get(&hostindexpath, 0), AMXS_SYNC_ONLY_A_TO_B);
    when_null_trace(ctx, clean, ERROR, "Problem creating Sync");
    hosts_set_sync_parameters(ctx);
    rv = amxs_sync_ctx_start_sync(ctx);
    when_failed_trace(rv, clean, ERROR, "Problem starting Hosts sync");

    info->path = aliaspath;
    info->ctx = ctx;
    info->host_index = host_index;
    rv = amxc_llist_append(&sync_info, &info->it);
    when_failed_trace(rv, clean, ERROR, "Problem amxc_llist_append - %i", rv);
    SAH_TRACEZ_INFO(ME, "Found new Host");
    goto exit;

clean:
    free(info);
    amxs_sync_ctx_delete(&ctx);
    amxc_string_delete(&aliaspath);
exit:
    amxc_string_clean(&indexpath);
    amxc_string_clean(&hostindexpath);
    return rv;
}

int hosts_destroy_object_sync(const cstring_t path) {
    hosts_sync_info_t* info = hosts_get_sync_info(path);
    if(info != NULL) {
        amxc_llist_it_clean(&info->it, delete_item);
        return 0;
    }
    return -1;
}
