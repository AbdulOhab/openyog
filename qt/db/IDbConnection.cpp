/* OpenYog — IDbConnection's reconnect (see the header): the rest of the
 * class is the drivers' own. */
#include "IDbConnection.h"
#include "IDbDriver.h"

/* quiet this long, the next statement pings first: servers drop an idle
 * connection after minutes or hours, and a burst of clicks never pings */
static constexpr qint64 kIdleCheckMs = 30 * 1000;

void IDbConnection::enableReconnect(const ConnectionParams &params, bool localInfile,
                                    ReopenedHook reopened)
{
    m_reconnect = std::make_unique<Reconnect>();
    m_reconnect->params = params;
    m_reconnect->localInfile = localInfile;
    m_reconnect->reopened = std::move(reopened);
    m_reconnect->sinceLast.start();
}

void IDbConnection::checkLink()
{
    if(!m_reconnect || m_reconnect->inside)
        return;
    Reconnect &r = *m_reconnect;
    const bool quiet = r.sinceLast.elapsed() >= kIdleCheckMs;
    r.sinceLast.start();
    if(!quiet && !lostServer())
        return;
    r.inside = true;
    if(!ping()) {
        QString error;
        IDbConnection *fresh =
            dbDriverFor(r.params.driverType)->connect(r.params, &error, r.localInfile);
        if(fresh) {
            swapHandle(fresh);
            std::swap(m_tunnel, fresh->m_tunnel);
            delete fresh; /* closes the dead handle, and its tunnel */
        }
        if(r.reopened)
            r.reopened(this, fresh != nullptr, error);
    }
    r.inside = false;
}
