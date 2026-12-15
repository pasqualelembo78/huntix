import unittest
from datetime import datetime, timedelta, timezone
from unittest.mock import Mock, patch

from reallife.orders import ORDER_WAIT_SECONDS, order_remaining_seconds, work
from reallife.skills import BUILDING_SKILLS, calculate_work_reward
from reallife.store import SKILL_CATALOG


class RealLifeRegressionTests(unittest.TestCase):
    def test_orders_cannot_be_completed_before_wait_period(self):
        now = datetime.now(timezone.utc)
        created_at = now - timedelta(seconds=ORDER_WAIT_SECONDS - 1)

        self.assertEqual(order_remaining_seconds(created_at, now), 1)
        self.assertEqual(
            order_remaining_seconds(
                now - timedelta(seconds=ORDER_WAIT_SECONDS), now
            ),
            0,
        )

    def test_work_uses_shared_skill_progress_and_player_needs(self):
        with (
            patch("reallife.store.get_skill_progress", return_value={"level": 1, "xp": 0}) as skill,
            patch(
                "reallife.store.get_needs",
                return_value={"sleep": 100, "fun": 100},
            ) as needs,
        ):
            result = calculate_work_reward("user-1", "RESTAURANT")

        self.assertEqual(result["skill_level"], 1)
        self.assertFalse(result["is_trainee"])
        self.assertEqual(result["reward"], 25)
        skill.assert_called_once_with("user-1", "cucina")
        needs.assert_called_once_with("user-1", "player")

    def test_every_work_skill_is_in_the_shared_catalog(self):
        self.assertTrue(
            {item["skill"] for item in BUILDING_SKILLS.values()}
            <= SKILL_CATALOG.keys()
        )

    def test_work_pays_and_awards_shared_skill_xp_in_one_transaction(self):
        cursor = Mock()
        cursor.fetchone.return_value = {"balance": 125}
        connection = Mock()
        connection.cursor.return_value = cursor
        reward = {
            "reward": 25,
            "base_reward": 25,
            "is_trainee": False,
            "skill_name": "cucina",
            "skill_level": 1,
            "skill_bonus": 1.0,
            "energy_penalty": 1.0,
            "mood_penalty": 1.0,
        }

        with (
            patch("reallife.orders.calculate_work_reward", return_value=reward),
            patch("reallife.orders.get_conn", return_value=connection),
            patch("reallife.orders.put_conn"),
            patch("reallife.store.add_skill_xp_in_transaction") as add_xp,
        ):
            result = work("user-1", "RESTAURANT")

        self.assertEqual(result["balance_after"], 125)
        add_xp.assert_called_once_with(cursor, "user-1", ["Cucina"], amount=20)
        connection.commit.assert_called_once()


if __name__ == "__main__":
    unittest.main()
