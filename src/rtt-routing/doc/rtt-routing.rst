RTT Routing Module
------------------

.. include:: replace.txt
.. highlight:: cpp

This module implements an RTT-aware flowlet-based load balancing protocol
for |ns3| data center simulations.

The protocol extends ``Ipv4RoutingProtocol`` and performs adaptive uplink
selection at leaf switches using measured TCP RTT information.

The design is inspired by CONGA-style in-network load balancing, but instead
of using congestion metrics propagated through packet headers, this module
uses smoothed RTT estimates derived from TCP behavior.

Model Description
*****************

The source code for the module lives in:

::

    src/rtt-routing

The protocol is intended for Clos/Fat-Tree style topologies with multiple
equal-cost uplinks between leaf and spine switches.

Each leaf switch independently maintains RTT estimates for its uplinks and
uses those estimates to select paths for new flowlets.

The protocol does not modify packets and does not require custom packet
headers.

Design
======

The routing protocol derives from:

::

    ns3::Ipv4RoutingProtocol

Flowlet switching is implemented similarly to CONGA:

* Existing flowlets remain pinned to a selected uplink
* A new path is selected only when the inter-packet gap exceeds a timeout

The flowlet timeout is dynamically determined as:

::

    timeout = RTT(selected uplink)

The module maintains two RTT values for every uplink:

* Raw RTT
* Smoothed RTT (EWMA)

RTT estimates are updated using:

.. math::

    RTT_{new}
    =
    (1 - \alpha) RTT_{old}
    +
    \alpha RTT_{sample}

where:

* :math:`\alpha` is the EWMA smoothing parameter
* :math:`RTT_{sample}` is the latest RTT measurement

Base RTT Initialization
=======================

If no RTT samples exist for a link, the protocol initializes the RTT using
the configured link propagation delay.

The base RTT is computed automatically from the PointToPoint channel delay:

.. math::

    BaseRTT = 4 \times LinkDelay

This approximates a minimal end-to-end RTT in a Clos topology.

Path Selection
===============

The module supports three path selection modes.

Weighted ECMP
#############

Weighted ECMP converts RTT values into inverse weights.

Given RTT values:

.. math::

    r_1, r_2, ..., r_n

The protocol computes:

.. math::

    w_i = r_{max} - r_i

Lower RTT paths therefore receive larger weights.

Packets are assigned probabilistically according to these weights.

Power-of-2 Random
#################

Two random uplinks are selected and the lower RTT path is chosen.

Power-of-2 Top2
###############

The two globally best RTT paths are identified and the better path is selected.

Scope and Limitations
=====================

The module currently:

* Operates only at leaf switches
* Supports IPv4 unicast traffic
* Assumes TCP RTT feedback is available externally
* Uses flowlet-based forwarding

The module currently does not:

* Modify packet headers
* Operate at spine switches
* Support multipath packet spraying
* Include congestion-feedback piggybacking
* Implement hardware queue models

References
==========

The design is inspired by:

* CONGA: Distributed Congestion-Aware Load Balancing for Datacenters
* HULA: Scalable Load Balancing Using Programmable Data Planes
* Flowlet Switching techniques for Clos networks

Usage
*****

Helpers
=======

The routing protocol can be installed using:

.. code-block:: cpp

    Ipv4RttRoutingHelper rttHelper;

    InternetStackHelper internet;

    internet.SetRoutingHelper(rttHelper);

    internet.Install(nodes);

Selection Mode
===============

The selection mode can be configured as:

.. code-block:: cpp

    routing->SetSelectionMode(
        Ipv4RttRouting::WEIGHTED_ECMP);

or:

.. code-block:: cpp

    routing->SetSelectionMode(
        Ipv4RttRouting::POWER_OF_2_RANDOM);

or:

.. code-block:: cpp

    routing->SetSelectionMode(
        Ipv4RttRouting::POWER_OF_2_TOP2);

RTT Updates
============

RTT samples are injected using:

.. code-block:: cpp

    routing->NotifyRtt(
        flowId,
        rttSample,
        reversePort);

Examples
========

Example programs are available in:

::

    src/rtt-routing/examples

Validation
**********

The module includes unit tests for:

* Route lookup
* RTT smoothing
* Routing object creation
* Selection mode configuration

The protocol is intended to be evaluated using simulation experiments on
Clos/Fat-Tree topologies with TCP traffic workloads.