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
#include "hosts_accesscontroller.h"

#include <stdlib.h>

#include <debug/sahtrace_macros.h>

#define ME "hosts-ac"

int hosts_accesscontroller_init(void) {
    return hosts_accesscontroller_clean();
}
int hosts_accesscontroller_clean(void) {
    amxc_string_t cmd;
    int rv = 0;

    amxc_string_init(&cmd, 0);
    amxc_string_setf(&cmd, "iptables -F FORWARD_Hosts_Block");

    rv = system(amxc_string_get(&cmd, 0));

    // Return value 1024 means iptables returned 4 (1024 shifted 8 times)
    // 4 means that iptables failed to acquire the xtables lock, meaning that some
    // other process is using iptables at the same time.
    // It is not a problem that this flush command fails, so in this case we do
    // not want to stop the hosts-manager from starting.
    if(rv == 1024) {
        rv = 0;
    }
    when_failed_trace(rv, exit, ERROR, "clean command: %s failed with: %i", amxc_string_get(&cmd, 0), rv);
    SAH_TRACEZ_INFO(ME, "clean command: %s", amxc_string_get(&cmd, 0));

    amxc_string_setf(&cmd, "ip6tables -F FORWARD6_Hosts_Block");

    rv = system(amxc_string_get(&cmd, 0));
    if(rv == 1024) {
        rv = 0;
    }
    when_failed_trace(rv, exit, ERROR, "clean command: %s failed with: %i", amxc_string_get(&cmd, 0), rv);
    SAH_TRACEZ_INFO(ME, "clean command: %s", amxc_string_get(&cmd, 0));

exit:
    amxc_string_clean(&cmd);
    return rv;

}

int hosts_accesscontroller_block_host(const cstring_t phy_address) {
    amxc_string_t block_cmd;
    int rv = 0;
    amxd_object_t* accesscontrol_object = NULL;

    amxc_string_init(&block_cmd, 0);

    when_str_empty(phy_address, exit);

    accesscontrol_object = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress=='%s']", phy_address);
    when_null_trace(accesscontrol_object, exit, ERROR, "AccessControl for %s does not exist.", phy_address);


    rv = amxd_object_set_value(bool, accesscontrol_object, "CurrectAccess", false);
    when_failed_trace(rv, exit, ERROR, "_BlockHost PhysAddress: %s - %i!", phy_address, rv);

    amxc_string_setf(&block_cmd, "iptables -A FORWARD_Hosts_Block -m mac --mac-source %s -j DROP", phy_address);

    rv = system(amxc_string_get(&block_cmd, 0));
    when_failed_trace(rv, exit, ERROR, "Block Host command: %s failed with: %i", amxc_string_get(&block_cmd, 0), rv);
    SAH_TRACEZ_INFO(ME, "Block Host command: %s", amxc_string_get(&block_cmd, 0));

    amxc_string_setf(&block_cmd, "ip6tables -A FORWARD6_Hosts_Block -m mac --mac-source %s -j DROP", phy_address);

    rv = system(amxc_string_get(&block_cmd, 0));
    when_failed_trace(rv, exit, ERROR, "Block Host command: %s failed with: %i", amxc_string_get(&block_cmd, 0), rv);
    SAH_TRACEZ_INFO(ME, "Block Host command: %s", amxc_string_get(&block_cmd, 0));

exit:
    amxc_string_clean(&block_cmd);
    return rv;

}
int hosts_accesscontroller_allow_host(const cstring_t phy_address) {
    amxc_string_t allow_cmd;
    int rv = 0;
    amxd_object_t* accesscontrol_object = NULL;

    amxc_string_init(&allow_cmd, 0);

    when_str_empty(phy_address, exit);

    accesscontrol_object = amxd_dm_findf(hosts_manager_get_dm(), "Hosts.AccessControl.[PhysAddress=='%s']", phy_address);
    when_null_trace(accesscontrol_object, exit, ERROR, "AccessControl for %s does not exist.", phy_address);

    rv = amxd_object_set_value(bool, accesscontrol_object, "CurrectAccess", true);
    when_failed_trace(rv, exit, ERROR, "_AllowHost PhysAddress: %s - %i!", phy_address, rv);

    amxc_string_setf(&allow_cmd, "iptables -D FORWARD_Hosts_Block -m mac --mac-source %s -j DROP", phy_address);

    rv = system(amxc_string_get(&allow_cmd, 0));
    when_failed_trace(rv, exit, ERROR, "Allow Host command: %s failed with: %i", amxc_string_get(&allow_cmd, 0), rv);
    SAH_TRACEZ_INFO(ME, "Allow Host command: %s", amxc_string_get(&allow_cmd, 0));

    amxc_string_setf(&allow_cmd, "ip6tables -D FORWARD6_Hosts_Block -m mac --mac-source %s -j DROP", phy_address);

    rv = system(amxc_string_get(&allow_cmd, 0));
    when_failed_trace(rv, exit, ERROR, "Allow Host command: %s failed with: %i", amxc_string_get(&allow_cmd, 0), rv);
    SAH_TRACEZ_INFO(ME, "Allow Host command: %s", amxc_string_get(&allow_cmd, 0));

exit:
    amxc_string_clean(&allow_cmd);
    return rv;

}
