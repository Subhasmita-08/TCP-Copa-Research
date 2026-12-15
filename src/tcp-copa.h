#ifndef TCP_COPA_H
#define TCP_COPA_H

#include "ns3/tcp-congestion-ops.h"
#include "ns3/nstime.h"

namespace ns3
{

class TcpCopa : public TcpCongestionOps
{
public:

    /**
     * \brief Get the TypeId of TcpCopa.
     */
    static TypeId GetTypeId (void);

    TcpCopa ();

    /**
     * \brief Copy constructor.
     */
    TcpCopa (const TcpCopa& sock);

    virtual ~TcpCopa ();

    /**
     * \brief Get the name of the congestion control algorithm.
     */
    virtual std::string GetName () const override;

    /**
     * \brief Create a copy of the congestion control object.
     */
    virtual Ptr<TcpCongestionOps> Fork () override;

    /**
     * \brief Calculate slow-start threshold.
     */
    virtual uint32_t GetSsThresh (
        Ptr<const TcpSocketState> tcb,
        uint32_t bytesInFlight) override;

    /**
     * \brief Called when ACKs are received and RTT is available.
     */
    virtual void PktsAcked (
        Ptr<TcpSocketState> tcb,
        uint32_t segmentsAcked,
        const Time& rtt) override;

    /**
     * \brief Congestion avoidance.
     */
    virtual void IncreaseWindow (
        Ptr<TcpSocketState> tcb,
        uint32_t segmentsAcked) override;

private:

    /**
     * \brief Update Copa congestion window.
     */
    void UpdateVelocity (
        Ptr<TcpSocketState> tcb,
        uint32_t segmentsAcked);

    /**
     * \brief Check competitive mode.
     */
    void CheckCompetitiveMode (
        Ptr<TcpSocketState> tcb);

private:

    /**
     * Copa delta parameter.
     *
     * Default value = 0.5
     */
    double m_delta;

    /**
     * Copa velocity parameter.
     */
    double m_velocity;

    /**
     * Minimum RTT observed so far.
     */
    Time m_minRtt;

    /**
     * Latest / standing RTT.
     */
    Time m_standingRtt;

    /**
     * Recent minimum RTT.
     */
    Time m_recentMinRtt;

    /**
     * Start of SRTT measurement window.
     */
    Time m_srttWindowStart;

    /**
     * Whether TCP is in slow start.
     */
    bool m_inSlowStart;

    /**
     * Whether Copa competitive mode is enabled.
     */
    bool m_competitiveMode;

    /**
     * Current direction of congestion-window change.
     *
     * 1  = increase
     * -1 = decrease
     * 0  = initial
     */
    int m_direction;

    /**
     * Previous direction.
     */
    int m_prevDirection;

    /**
     * Number of consecutive RTTs
     * having the same direction.
     */
    uint32_t m_sameDirectionRttCount;

    /**
     * Maximum RTT during current RTT window.
     */
    Time m_rttMax4Rtt;

    /**
     * Minimum RTT during current RTT window.
     */
    Time m_rttMin4Rtt;

    /**
     * Start of current RTT window.
     */
    Time m_windowStartCheck;

    /**
     * Last RTT update window.
     */
    Time m_lastRttUpdateWindow;

    /**
     * Congestion window at start of RTT.
     */
    uint32_t m_cwndAtRttStart;
};

} // namespace ns3

#endif /* TCP_COPA_H */
