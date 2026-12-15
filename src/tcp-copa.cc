#include "tcp-copa.h"

#include "ns3/log.h"
#include "ns3/simulator.h"
#include "ns3/double.h"
#include "ns3/boolean.h"

#include <algorithm>
#include <cmath>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE ("TcpCopa");

NS_OBJECT_ENSURE_REGISTERED (TcpCopa);

TypeId
TcpCopa::GetTypeId (void)
{
    static TypeId tid =
        TypeId ("ns3::TcpCopa")
            .SetParent<TcpCongestionOps> ()
            .SetGroupName ("Internet")
            .AddConstructor<TcpCopa> ()
            .AddAttribute (
                "Delta",
                "Copa delta parameter.",
                DoubleValue (0.5),
                MakeDoubleAccessor (&TcpCopa::m_delta),
                MakeDoubleChecker<double> (0.01, 1.0));

    return tid;
}

TcpCopa::TcpCopa ()
    : TcpCongestionOps (),
      m_delta (0.5),
      m_velocity (1.0),
      m_minRtt (Time::Max ()),
      m_standingRtt (Time::Max ()),
      m_recentMinRtt (Time::Max ()),
      m_srttWindowStart (Seconds (0)),
      m_inSlowStart (true),
      m_competitiveMode (false),
      m_direction (0),
      m_prevDirection (0),
      m_sameDirectionRttCount (0),
      m_rttMax4Rtt (Time::Min ()),
      m_rttMin4Rtt (Time::Max ()),
      m_windowStartCheck (Seconds (0)),
      m_lastRttUpdateWindow (Seconds (0)),
      m_cwndAtRttStart (0)
{
}

TcpCopa::TcpCopa (const TcpCopa& sock)
    : TcpCongestionOps (sock),
      m_delta (sock.m_delta),
      m_velocity (sock.m_velocity),
      m_minRtt (sock.m_minRtt),
      m_standingRtt (sock.m_standingRtt),
      m_recentMinRtt (sock.m_recentMinRtt),
      m_srttWindowStart (sock.m_srttWindowStart),
      m_inSlowStart (sock.m_inSlowStart),
      m_competitiveMode (sock.m_competitiveMode),
      m_direction (sock.m_direction),
      m_prevDirection (sock.m_prevDirection),
      m_sameDirectionRttCount (sock.m_sameDirectionRttCount),
      m_rttMax4Rtt (sock.m_rttMax4Rtt),
      m_rttMin4Rtt (sock.m_rttMin4Rtt),
      m_windowStartCheck (sock.m_windowStartCheck),
      m_lastRttUpdateWindow (sock.m_lastRttUpdateWindow),
      m_cwndAtRttStart (sock.m_cwndAtRttStart)
{
}

TcpCopa::~TcpCopa ()
{
}

std::string
TcpCopa::GetName () const
{
    return "TcpCopa";
}

Ptr<TcpCongestionOps>
TcpCopa::Fork ()
{
    return CopyObject<TcpCopa> (this);
}

uint32_t
TcpCopa::GetSsThresh (
    Ptr<const TcpSocketState> tcb,
    uint32_t bytesInFlight)
{
    return std::max (
        2 * tcb->m_segmentSize,
        tcb->m_cWnd.Get () / 2);
}

void
TcpCopa::PktsAcked (
    Ptr<TcpSocketState> tcb,
    uint32_t segmentsAcked,
    const Time& rtt)
{
    if (rtt.IsZero ())
    {
        return;
    }

    if (m_minRtt == Time::Max () || rtt < m_minRtt)
    {
        m_minRtt = rtt;
    }

    m_standingRtt = rtt;

    if (m_recentMinRtt == Time::Max () || rtt < m_recentMinRtt)
    {
        m_recentMinRtt = rtt;
    }

    if (m_rttMin4Rtt == Time::Max () || rtt < m_rttMin4Rtt)
    {
        m_rttMin4Rtt = rtt;
    }

    if (m_rttMax4Rtt == Time::Min () || rtt > m_rttMax4Rtt)
    {
        m_rttMax4Rtt = rtt;
    }

    UpdateVelocity (tcb, segmentsAcked);
}

void
TcpCopa::UpdateVelocity (
    Ptr<TcpSocketState> tcb,
    uint32_t segmentsAcked)
{
    if (m_minRtt == Time::Max () || m_standingRtt == Time::Max ())
    {
        return;
    }

    Time queuingDelay = m_standingRtt - m_minRtt;

    if (queuingDelay.IsZero () || queuingDelay.IsNegative ())
    {
        queuingDelay = MicroSeconds (1);
    }

    double targetRate =
        1.0 / (m_delta * queuingDelay.GetSeconds ());

    double cwndPackets =
        static_cast<double> (tcb->m_cWnd.Get ()) /
        static_cast<double> (tcb->m_segmentSize);

    double currentRate =
        cwndPackets / m_standingRtt.GetSeconds ();

    if (tcb->m_cWnd < tcb->m_ssThresh)
    {
        m_inSlowStart = true;
        tcb->m_cWnd += tcb->m_segmentSize * segmentsAcked;
        return;
    }

    m_inSlowStart = false;

    double cwnd = static_cast<double> (tcb->m_cWnd.Get ());
    double velocity = m_velocity;

    if (velocity <= 0.0)
    {
        velocity = 1.0;
    }

    if (currentRate <= targetRate)
    {
        m_direction = 1;

        double increasePackets =
            velocity / (m_delta * cwndPackets);

        double increaseBytes =
            increasePackets * static_cast<double> (tcb->m_segmentSize);

        uint32_t increase =
            static_cast<uint32_t> (std::max (1.0, increaseBytes));

        tcb->m_cWnd += increase;
    }
    else
    {
        m_direction = -1;

        double decreasePackets =
            velocity / (m_delta * cwndPackets);

        double decreaseBytes =
            decreasePackets * static_cast<double> (tcb->m_segmentSize);

        uint32_t decrease =
            static_cast<uint32_t> (std::max (1.0, decreaseBytes));

        if (tcb->m_cWnd.Get () > tcb->m_segmentSize)
        {
            if (decrease >= tcb->m_cWnd.Get ())
            {
                tcb->m_cWnd = tcb->m_segmentSize;
            }
            else
            {
                tcb->m_cWnd -= decrease;
            }
        }
    }

    if (m_direction == m_prevDirection)
    {
        m_sameDirectionRttCount++;
    }
    else
    {
        m_sameDirectionRttCount = 1;
    }

    m_prevDirection = m_direction;

    CheckCompetitiveMode (tcb);
}
void
TcpCopa::IncreaseWindow (
    Ptr<TcpSocketState> tcb,
    uint32_t segmentsAcked)
{
    if (segmentsAcked == 0)
    {
        return;
    }

    UpdateVelocity (tcb, segmentsAcked);
}

void
TcpCopa::CheckCompetitiveMode (
    Ptr<TcpSocketState> tcb)
{
    if (m_sameDirectionRttCount >= 4)
    {
        // Placeholder for competitive mode
    }
}

} // namespace ns3

