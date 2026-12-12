#include "cloud.h"
#include "sv_ajustes.h"
#include "sv_ajustes_cloud.h"

#define POLL_SECONDS 60.0f

static int ticket = 0;
static float since_last = POLL_SECONDS;   // A primeira leitura sai logo

void sv_ajustes_cloud_update(float dt)
{
    cloud_result result;

    sv_ajustes_tick(dt);   // Anda os valores em vigor, com ou sem nuvem
    if (!cloud_enabled()) return;

    if (ticket != 0)
    {
        if (cloud_poll(ticket, &result))
        {
            SvAjustesData data;

            ticket = 0;
            // Resposta que não dá para entender, sem internet ou servidor sem a função: segue com o que já valia
            if (result.status == CLOUD_OK && result.text != NULL && sv_ajustes_parse(result.text, &data)) sv_ajustes_set_site(&data);
            cloud_result_free(&result);
        }
        return;
    }
    since_last += dt;
    if (since_last >= POLL_SECONDS)
    {
        since_last = 0.0f;
        ticket = cloud_read_adjustments();
    }
}
