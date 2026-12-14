package com.intelligame.huntix

import com.intelligame.huntix.viewmodel.orderPlayersForTurnMode
import kotlin.random.Random
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class IndoorFlowTest {

    @Test
    fun sequentialTurnOrderKeepsTheEnteredOrder() {
        val players = listOf("Ada", "Bruno", "Cecilia")

        assertEquals(players, orderPlayersForTurnMode(players, "sequential"))
    }

    @Test
    fun randomTurnOrderIsAShuffledPermutation() {
        val players = listOf("Ada", "Bruno", "Cecilia", "Dario", "Elena")
        val ordered = orderPlayersForTurnMode(players, "random", Random(42))

        assertEquals(players.size, ordered.size)
        assertEquals(players.toSet(), ordered.toSet())
        assertNotEquals(players, ordered)
    }

    @Test
    fun roomScanCompletesAtTimeLimitWithoutFivePlanes() {
        assertFalse(isRoomScanComplete(1, 59_999L, 5, 4_000L, 60_000L))
        assertTrue(isRoomScanComplete(1, 60_000L, 5, 4_000L, 60_000L))
    }

    @Test
    fun roomScanStillRequiresMinimumDurationWhenEnoughPlanesAreFound() {
        assertFalse(isRoomScanComplete(5, 3_999L, 5, 4_000L, 60_000L))
        assertTrue(isRoomScanComplete(5, 4_000L, 5, 4_000L, 60_000L))
    }
}
