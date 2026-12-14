package com.intelligame.huntix

import android.os.Handler
import android.os.Looper
import com.google.ar.core.Anchor
import com.google.ar.core.Anchor.CloudAnchorState
import com.google.ar.core.Session
import io.github.sceneview.ar.node.AnchorNode

object IndoorArSync {
    var hasPendingOperations: Boolean = false
    var onSafeResolved: ((Anchor) -> Unit)? = null
    var onResolvingError: ((Int, String) -> Unit)? = null
    var onSafeHosted: ((String) -> Unit)? = null
    var onCloudAnchorUnavailable: (() -> Unit)? = null
    var onHostingError: ((Int, String) -> Unit)? = null
    var onEggHosted: ((Int, String) -> Unit)? = null
    var onEggResolved: ((Int, Anchor) -> Unit)? = null

    // Durata delle Cloud Anchor delle stanze (giorni). Max ARCore = 365.
    // 30 giorni = le stanze restano "fuse" con l'ambiente per un mese intero.
    var ROOM_ANCHOR_TTL_DAYS = 30

    private val handler = Handler(Looper.getMainLooper())
    private var hostedSafe: Anchor? = null
    private var resolvingSafe: Anchor? = null
    private var hostedEgg: Pair<Int, Anchor>? = null
    private var resolvingEgg: Pair<Int, Anchor>? = null

    fun clearCallbacks() {
        onSafeResolved = null; onResolvingError = null; onSafeHosted = null
        onCloudAnchorUnavailable = null; onHostingError = null; onEggHosted = null; onEggResolved = null
    }
    fun reset() {
        clearCallbacks(); hasPendingOperations = false
        hostedSafe = null; resolvingSafe = null; hostedEgg = null; resolvingEgg = null
        pendingHosts.clear(); hostingEgg = false
        handler.removeCallbacksAndMessages(null)
    }

    // ── Safe ──────────────────────────────────────────────────────

    fun hostSafeAnchor(session: Session, anchor: Anchor) {
        hasPendingOperations = true
        val hosted = runCatching { session.hostCloudAnchorWithTtl(anchor, ROOM_ANCHOR_TTL_DAYS) }.getOrElse { e ->
            hasPendingOperations = false
            onHostingError?.invoke(-1, e.message ?: "host failed")
            return
        }
        hostedSafe = hosted
        pollHostSafe()
    }

    private fun pollHostSafe() {
        val a = hostedSafe ?: return
        when (val st = a.cloudAnchorState) {
            CloudAnchorState.SUCCESS -> {
                hasPendingOperations = false
                onSafeHosted?.invoke(a.cloudAnchorId)
                hostedSafe = null
            }
            CloudAnchorState.ERROR_NOT_AUTHORIZED, CloudAnchorState.ERROR_RESOURCE_EXHAUSTED -> {
                hasPendingOperations = false
                onCloudAnchorUnavailable?.invoke()
                hostedSafe = null
            }
            CloudAnchorState.NONE -> handler.postDelayed({ pollHostSafe() }, 250)
            else -> {
                if (st.name.startsWith("ERROR")) {
                    hasPendingOperations = false
                    onHostingError?.invoke(-1, st.name)
                    hostedSafe = null
                } else {
                    handler.postDelayed({ pollHostSafe() }, 250)
                }
            }
        }
    }

    fun resolveSafeAnchor(session: Session, anchorId: String) {
        hasPendingOperations = true
        val resolved = runCatching { session.resolveCloudAnchor(anchorId) }.getOrElse { e ->
            hasPendingOperations = false
            onResolvingError?.invoke(-1, e.message ?: "resolve failed")
            return
        }
        resolvingSafe = resolved
        pollResolveSafe()
    }

    private fun pollResolveSafe() {
        val a = resolvingSafe ?: return
        when (val st = a.cloudAnchorState) {
            CloudAnchorState.SUCCESS -> {
                hasPendingOperations = false
                onSafeResolved?.invoke(a)
                resolvingSafe = null
            }
            CloudAnchorState.ERROR_NOT_AUTHORIZED, CloudAnchorState.ERROR_RESOURCE_EXHAUSTED -> {
                hasPendingOperations = false
                onCloudAnchorUnavailable?.invoke()
                resolvingSafe = null
            }
            CloudAnchorState.NONE -> handler.postDelayed({ pollResolveSafe() }, 250)
            else -> {
                if (st.name.startsWith("ERROR")) {
                    hasPendingOperations = false
                    onResolvingError?.invoke(-1, st.name)
                    resolvingSafe = null
                } else {
                    handler.postDelayed({ pollResolveSafe() }, 250)
                }
            }
        }
    }

    // ── Eggs ─────────────────────────────────────────────────────

    private val pendingHosts = mutableListOf<Pair<Int, Anchor>>()
    private var hostingEgg = false

    fun hostEggAnchor(session: Session, anchor: Anchor, idx: Int, colorIdx: Int, shape: String, isTrap: Boolean) {
        hasPendingOperations = true
        val hosted = runCatching { session.hostCloudAnchorWithTtl(anchor, ROOM_ANCHOR_TTL_DAYS) }.getOrElse { e ->
            hasPendingOperations = false
            onHostingError?.invoke(idx, e.message ?: "host egg failed")
            return
        }
        pendingHosts.add(idx to hosted)
        if (!hostingEgg) pollNextHost()
    }

    private fun pollNextHost() {
        if (pendingHosts.isEmpty()) { hostingEgg = false; hasPendingOperations = false; return }
        hostingEgg = true
        val (idx, a) = pendingHosts[0]
        when (val st = a.cloudAnchorState) {
            CloudAnchorState.SUCCESS -> {
                pendingHosts.removeAt(0)
                onEggHosted?.invoke(idx, a.cloudAnchorId)
                pollNextHost()
            }
            CloudAnchorState.ERROR_NOT_AUTHORIZED, CloudAnchorState.ERROR_RESOURCE_EXHAUSTED -> {
                pendingHosts.removeAt(0)
                onCloudAnchorUnavailable?.invoke()
                pollNextHost()
            }
            CloudAnchorState.NONE -> handler.postDelayed({ pollNextHost() }, 250)
            else -> {
                if (st.name.startsWith("ERROR")) {
                    pendingHosts.removeAt(0)
                    onHostingError?.invoke(idx, st.name)
                    pollNextHost()
                } else {
                    handler.postDelayed({ pollNextHost() }, 250)
                }
            }
        }
    }

    fun resolveEggAnchor(session: Session, cloudId: String, idx: Int) {
        hasPendingOperations = true
        val resolved = runCatching { session.resolveCloudAnchor(cloudId) }.getOrElse { e ->
            hasPendingOperations = false
            onResolvingError?.invoke(idx, e.message ?: "resolve egg failed")
            return
        }
        resolvingEgg = idx to resolved
        pollResolveEgg()
    }

    private fun pollResolveEgg() {
        val (idx, a) = resolvingEgg ?: return
        when (val st = a.cloudAnchorState) {
            CloudAnchorState.SUCCESS -> {
                hasPendingOperations = false
                onEggResolved?.invoke(idx, a)
                resolvingEgg = null
            }
            CloudAnchorState.ERROR_NOT_AUTHORIZED, CloudAnchorState.ERROR_RESOURCE_EXHAUSTED -> {
                hasPendingOperations = false
                onCloudAnchorUnavailable?.invoke()
                resolvingEgg = null
            }
            CloudAnchorState.NONE -> handler.postDelayed({ pollResolveEgg() }, 250)
            else -> {
                if (st.name.startsWith("ERROR")) {
                    hasPendingOperations = false
                    onResolvingError?.invoke(idx, st.name)
                    resolvingEgg = null
                } else {
                    handler.postDelayed({ pollResolveEgg() }, 250)
                }
            }
        }
    }
}
