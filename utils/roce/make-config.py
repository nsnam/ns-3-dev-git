#! /usr/bin/env python3
"""Write a PackSim multiplane config with any number of pods.

The layout is the one of PackSim's reference configs
`{all-to-all,ring-all-reduce}-{2,4,512}pod.json`, derived from those files:

- A pod has 32 hosts of 8 accelerators. Accelerator `a` of host `h` in pod `p` is
  `accel{a}.h{h}.p{p}`, id [1, p, h, a].
- Plane `s` (1..8) has one T0 per pod, `t0sw{s}.p{p}`, id [2, p, s], linked to all
  256 accelerators of the pod, and 256 T1s, `t1sw{n}.s{s}`, id [3, s, n], each with
  one link to the plane's T0 of every pod.
- T0 buffers: 2 buffers of 256 ports. T1 buffers: 2 buffers of P/2 ports. A buffer
  of k ports has 264209 + 1017 k cells and a 1000 k cell headroom pool.
- Jobs: 32 ranks each, 4 whole hosts picked at random, ranks sorted by id.

The output is written as it is generated (json indent 2, as the originals), so
512 pods take about 1.5 GB of disk but little memory. With `--hosts-from` the job
host sets are copied from an existing config instead of drawn, which makes the
output identical to that config.

    utils/roce/make-config.py --pods 8 --workload a2a --out all-to-all-8pod.json
"""

import argparse
import json
import random
import sys

HOSTS = 32  # hosts per pod
ACCELS = 8  # accelerators per host = planes
T1S = 256  # T1 switches per plane
HOSTS_PER_JOB = 4

PORT_RSVD = 17
MAX_HDRM = 1000
SHARED_CELLS = 264209

PORT = {
    "port": 0,
    "portRsvdCells": PORT_RSVD,
    "portMaxSharedCells": 2147483647,
    "xonHystCells": 19,
    "pgs": [
        {
            "priority": 0,
            "rsvdCells": 0,
            "canUsePortRsvd": True,
            "dynamicSharing": True,
            "alpha": 0.25,
            "maxSharedCells": 2147483647,
            "xonHystCells": 19,
            "maxHdrmCells": MAX_HDRM,
            "lossless": True,
            "pfc": True,
        }
    ],
    "queueCfg": [
        {
            "wredEcnCfg": {
                "queueProfileCfg": 0,
                "minQSizeWRED": 0,
                "maxQSizeWRED": 0,
                "dropRateWRED": 0,
                "exp": 0,
                "averagingPeriod": 0,
                "minQSizeECN": 0,
                "maxQSizeECN": 0,
                "markRateECN": 0,
            },
            "coloredWredEcnCfgs": {},
        }
    ],
    "queueScheduleCfg": 0,
    "queueFilterCfg": {
        "field": 1,
        "fieldToQueue": {str(8 * i): 0 for i in range(8)},
        "fieldToColor": {},
        "minQSizeThreshold": 30000,
        "maxQSizeThreshold": 60000,
    },
    "ucQueues": [],
    "isIngrPort": True,
    "isEgrPort": False,
}

NIC = {
    "writeEff": 100,
    "readGbps": 800,
    "readLatencyNs": 500,
    "maxQpDepth": -1,
    "allowReachableRoutesOnly": False,
    "speed": "100Gbps",
    "mtu": 4200,
    "ackCoalescingFactor": 2147483647,
    "queueScheduleCfg": 3,
    "txLatencyNs": 0,
    "rxLatencyNs": 0,
    "queueFilterCfg": {
        "field": 1,
        "fieldToQueue": {str(8 * i): i for i in range(8)},
        "fieldToColor": {},
        "minQSizeThreshold": 30000,
        "maxQSizeThreshold": 60000,
    },
    "queueCfg": [
        {
            "wredEcnCfg": {
                "queueProfileCfg": 0,
                "minQSizeWRED": 5000,
                "maxQSizeWRED": 200000,
                "dropRateWRED": 100,
                "exp": 0,
                "averagingPeriod": 7,
                "minQSizeECN": 5000,
                "maxQSizeECN": 200000,
                "markRateECN": 100,
            },
            "coloredWredEcnCfgs": {},
        }
    ],
    "dcqcnCfg": {
        "npCnpPrio": 1,
        "rpDceTcpG": 1023,
        "rpDceTcpRtt": 1,
        "rpInitialAlpha": 1023,
        "rpMinDecFac": 50,
        "rpMinRate": 1.5,
        "rpGd": 11,
        "rpRateReduceMonitorPeriod": 25000,
        "rpClampTgtRate": False,
        "rpClampTgtRateAti": True,
        "rpTimerReset": 50,
        "rpByteReset": 32767,
        "rpThreshold": 2,
        "rpAiRate": 100,
        "rpHaiRate": 50,
        "dcqcnEnable": False,
        "byteCntEnable": False,
        "rateLimiterBucketSize": 262144,
        "rateLimiterRefreshPeriodNs": 1000,
    },
    "pktDropCfg": {
        "dropPktType": 0,
        "numBurstDrops": 10,
        "numBurstDropIntrvl": 1048576,
        "randDropRange": 100,
    },
    "outofOrderPktSupport": True,
    "perCosBufferSize": [1048576],
    "perCosXon": [991947],
    "perCosXoff": [996147],
    "ackCos": 0,
    "dataCos": 1,
    "transport": {"roceV2": {"congestionControl": {"dummy": {}}, "lossRecovery": {"dummy": {}}}},
    "netDeviceSnapshotIntervalNs": -1,
    "enableChromeTracing": False,
    "nicSize": 1,
}

WORKLOADS = {
    "a2a": (
        "A2A",
        {
            "allToAll": {
                "sizeBytes": 134217728,
                "numChunks": 16,
                "maxChunksInFlight": 16,
                "vectorizedSizesBytes": [],
                "msgDelaysNs": [],
                "usePxn": False,
                "numGpusPerNvDomain": 1,
                "workloadMode": 1,
            }
        },
    ),
    "ar": (
        "AR_RING",
        {
            "allReduce": {
                "sizeBytes": 134217728,
                "algorithm": 1,
                "numChunks": 16,
                "maxChunksInFlight": 16,
                "numRails": 1,
                "shardingOptions": {"numRails": 8, "shardingAlgorithm": 0},
                "nicSelectionMode": 0,
            }
        },
    ),
}


def accel_name(p, h, a):
    return f"accel{a:03d}.h{h:03d}.p{p:03d}"


def t0_name(p, s):
    return f"t0sw{s:03d}.p{p:03d}"


def t1_name(n, s):
    return f"t1sw{n:03d}.s{s:03d}"


class Fabric:
    def __init__(self, pods):
        self.pods = pods
        self.t1Base = ACCELS * pods * HOSTS * ACCELS

    def accel_link(self, p, h, a, s):
        """Link between accelerator (p, h, a) and the plane-s T0 of pod p."""
        return ((s - 1) * self.pods + (p - 1)) * HOSTS * ACCELS + (a - 1) * HOSTS + (h - 1)

    def t1_link(self, p, s, n):
        """Link between the plane-s T0 of pod p and T1 n of plane s."""
        return self.t1Base + ((n - 1) * ACCELS + (s - 1)) * self.pods + (p - 1)

    def num_links(self):
        return 2 * self.t1Base


def buffer(ports):
    ps = {}
    for port in ports:
        entry = dict(PORT)
        entry["port"] = port
        ps[str(port)] = entry
    return {
        "cellSizeBytes": 254,
        "totalCells": SHARED_CELLS + len(ports) * (MAX_HDRM + PORT_RSVD),
        "headroomPoolCells": len(ports) * MAX_HDRM,
        "ports": ps,
        "_calcSharedBufferCells": 0,
        "_calcSharedBufferCellsEgr": 0,
    }


def switch_config(bufPorts, groups):
    single = {}
    for i, ports in enumerate(bufPorts):
        for port in ports:
            single[port] = i
    return {
        "bufs": [buffer(ports) for ports in bufPorts],
        "portGroups": groups,
        "egressBufs": [],
        "pipelineDelayNs": 1200,
        "expDelayNs": 0,
        "portToBufMap": {"singleMap": {str(k): single[k] for k in sorted(single)}, "pairMap": {}},
        "useIngress": True,
        "useEgress": False,
        "egressAdmissionCheckEnable": False,
        "enableFatalOnDrop": True,
    }


def switch_config_map(pods):
    # T0 port numbers: downlinks take the first half of each buffer, uplinks
    # the second
    down = HOSTS * ACCELS
    half = down // 2
    t0 = switch_config(
        [list(range(0, down)), list(range(down, 2 * down))],
        {
            "downlinks": list(range(0, half)) + list(range(down, down + half)),
            "uplinks": list(range(half, down)) + list(range(down + half, 2 * down)),
        },
    )
    if pods % 2 == 0:
        t1Bufs = [list(range(0, pods // 2)), list(range(pods // 2, pods))]
    else:
        t1Bufs = [list(range(pods))]
    t1 = switch_config(t1Bufs, {"downlinks": list(range(pods))})
    return {"T0": t0, "T1": t1}


def route(links, tiebreak):
    return {"links": links, "tiebreak": {tiebreak: {}} if tiebreak else {}}


def nodes(f):
    for a in range(1, ACCELS + 1):
        for h in range(1, HOSTS + 1):
            for p in range(1, f.pods + 1):
                lpm = {
                    "prefixTable": {},
                    "validPrefixLengths": [],
                    "defaultRoute": route(
                        [f.accel_link(p, h, a, s) for s in range(1, ACCELS + 1)], "spray"
                    ),
                }
                yield accel_name(p, h, a), {
                    "name": accel_name(p, h, a),
                    "id": [1, p, h, a],
                    "lpmSpec": lpm,
                    "type": 0,
                    "role": "ACCEL",
                    "systemId": 0,
                    "endpointCfgs": [
                        {
                            "nicConfig": "default",
                            "linkIds": [],
                            "nicIds": [[1, p, h, a]],
                            "lpmSpec": lpm,
                            "portIds": [],
                            "portIdx": 0,
                        }
                    ],
                    "nvDomain": (p - 1) * HOSTS * ACCELS + (h - 1) * ACCELS + a,
                }
    for s in range(1, ACCELS + 1):
        for p in range(1, f.pods + 1):
            table = {}
            for h in range(1, HOSTS + 1):
                for a in range(1, ACCELS + 1):
                    table[f"1.{p}.{h}.{a}"] = route([f.accel_link(p, h, a, s)], "ecmp")
            yield t0_name(p, s), {
                "name": t0_name(p, s),
                "id": [2, p, s],
                "lpmSpec": {
                    "prefixTable": table,
                    "validPrefixLengths": [4],
                    "defaultRoute": route(
                        [f.t1_link(p, s, n) for n in range(1, T1S + 1)], "spray"
                    ),
                },
                "type": 4,
                "role": "T0",
                "systemId": 0,
                "endpointCfgs": [],
                "nvDomain": 0,
            }
    for n in range(1, T1S + 1):
        for s in range(1, ACCELS + 1):
            table = {f"1.{p}": route([f.t1_link(p, s, n)], "ecmp") for p in range(1, f.pods + 1)}
            yield t1_name(n, s), {
                "name": t1_name(n, s),
                "id": [3, s, n],
                "lpmSpec": {
                    "prefixTable": table,
                    "validPrefixLengths": [2],
                    "defaultRoute": route([], None),
                },
                "type": 4,
                "role": "T1",
                "systemId": 0,
                "endpointCfgs": [],
                "nvDomain": 0,
            }


def link(linkId, node1, node2, group1, group2):
    return {
        "linkId": linkId,
        "node1": node1,
        "node2": node2,
        "sourceAddress": [],
        "destinationAddress": [],
        "node1PortGroup": group1,
        "node2PortGroup": group2,
        "speed": "100Gbps",
        "status": 1,
        "log10Ber": 1,
        "linkFlapDelayNs": 0,
        "delayConfig": {"delayNs": 500, "expDelayNs": 0},
    }


def links(f):
    for s in range(1, ACCELS + 1):
        for p in range(1, f.pods + 1):
            for a in range(1, ACCELS + 1):
                for h in range(1, HOSTS + 1):
                    yield link(
                        f.accel_link(p, h, a, s),
                        accel_name(p, h, a),
                        t0_name(p, s),
                        "uplinks",
                        "downlinks",
                    )
    for n in range(1, T1S + 1):
        for s in range(1, ACCELS + 1):
            for p in range(1, f.pods + 1):
                yield link(f.t1_link(p, s, n), t0_name(p, s), t1_name(n, s), "uplinks", "downlinks")


def job_hosts(pods, seed, hostsFrom):
    """Return a list of jobs, each a list of (pod, host)."""
    if hostsFrom:
        with open(hostsFrom) as fh:
            ws = json.load(fh)["newWorkloadSchedule"]["workloads"]
        jobs = []
        for w in ws:
            hs = []
            for r in range(w["numEndpoints"]):
                i = w["rankToId"][str(r)]
                if (i[1], i[2]) not in hs:
                    hs.append((i[1], i[2]))
            jobs.append(hs)
        return jobs
    hosts = [(p, h) for p in range(1, pods + 1) for h in range(1, HOSTS + 1)]
    random.Random(seed).shuffle(hosts)
    return [
        sorted(hosts[i : i + HOSTS_PER_JOB]) for i in range(0, len(hosts), HOSTS_PER_JOB)
    ]


def workloads(kind, jobs):
    prefix, config = WORKLOADS[kind]
    for j, hs in enumerate(jobs):
        ids = sorted([1, p, h, a] for p, h in hs for a in range(1, ACCELS + 1))
        yield {
            "name": f"{prefix}_{j}",
            "workloadId": j,
            "numEndpoints": len(ids),
            "sortRanks": True,
            "startTimeNs": 0,
            "maxStaggeredStartTimeNs": 0,
            "explicitStaggeredStartTimeNs": [],
            "config": config,
            "rankToId": {str(r): i for r, i in enumerate(ids)},
            "metadata": {},
            "rankToIdList": {str(r): [i] for r, i in enumerate(ids)},
            "qpTemplates": [],
            "qpnPairMap": {},
            "rankToNvDomain": {
                str(r): (i[1] - 1) * HOSTS * ACCELS + (i[2] - 1) * ACCELS + i[3]
                for r, i in enumerate(ids)
            },
            "nicQpnPairMap": {},
            "qpnPortConfigs": {},
        }


class Writer:
    """Streams indent-2 JSON, so that big maps never sit in memory whole."""

    def __init__(self, out):
        self.out = out

    def value(self, v, depth):
        text = json.dumps(v, indent=2)
        self.out.write(text.replace("\n", "\n" + "  " * depth))

    def items(self, pairs, depth, isMap):
        """Write a map (pairs of key, value) or a list (pairs of None, value)."""
        self.out.write("{" if isMap else "[")
        pad = "\n" + "  " * (depth + 1)
        first = True
        for k, v in pairs:
            self.out.write(("" if first else ",") + pad)
            first = False
            if isMap:
                self.out.write(json.dumps(k) + ": ")
            if callable(v):
                v(depth + 1)
            else:
                self.value(v, depth + 1)
        if not first:
            self.out.write("\n" + "  " * depth)
        self.out.write("}" if isMap else "]")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    ap.add_argument("--pods", type=int, required=True)
    ap.add_argument("--workload", choices=sorted(WORKLOADS), required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--seed", type=int, default=1, help="seed of the job host draw")
    ap.add_argument("--hosts-from", help="copy the job host sets of this config")
    args = ap.parse_args()
    if args.pods < 1:
        sys.exit("--pods must be >= 1")

    f = Fabric(args.pods)
    jobs = job_hosts(args.pods, args.seed, args.hosts_from)
    with open(args.out, "w") as out:
        w = Writer(out)
        topo = [
            ("nodes", lambda d: w.items(nodes(f), d, True)),
            ("links", lambda d: w.items(((str(l["linkId"]), l) for l in links(f)), d, True)),
            ("fullPrefixLength", 0),
            ("name", "multiplane"),
            ("switchType", 0),
        ]
        sched = [
            ("unit", 1),
            ("method", 2),
            ("workloads", lambda d: w.items(((None, x) for x in workloads(args.workload, jobs)), d, False)),
            ("workloadNameInfos", {}),
        ]
        top = [
            ("snapshotIntervalNs", -1),
            ("conditionalTraceIntervalsNs", {}),
            ("random", {"seed": 1, "useDeterministicSeed": True}),
            ("snapshotNodes", []),
            ("switchConfigMap", switch_config_map(args.pods)),
            ("nicConfigMap", {}),
            ("nic", NIC),
            ("flex_topology", lambda d: w.items(topo, d, True)),
            (
                "jobInfo",
                {
                    "configPath": "",
                    "resultPath": "",
                    "launchUser": "",
                    "launchTime": 0,
                    "sweepId": "",
                    "sweepParametersJson": "",
                },
            ),
            ("name", ""),
            ("newWorkloadSchedule", lambda d: w.items(sched, d, True)),
            ("includeConfigInResults", True),
            ("allowIncompleteWorkloads", False),
        ]
        w.items(top, 0, True)
        out.write("\n")


if __name__ == "__main__":
    main()
