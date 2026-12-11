from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from automindai_memory import MemoryRecord
from postgres_memory_repository import PostgresMemoryRepository


class Cursor:
    def __init__(self):
        self.statements = []
        self.rowcount = 1
        self.result = None

    def execute(self, sql, params=None):
        self.statements.append((sql, params))

    def fetchone(self):
        return self.result

    def fetchall(self):
        return []

    def close(self):
        pass


class Connection:
    def __init__(self):
        self.cur = Cursor()
        self.committed = False
        self.rolled_back = False
        self.closed = False

    def cursor(self):
        return self.cur

    def commit(self):
        self.committed = True

    def rollback(self):
        self.rolled_back = True

    def close(self):
        self.closed = True


def test_migration_creates_versioned_schema_and_indexes():
    conn = Connection()
    repository = PostgresMemoryRepository(lambda: conn)
    repository.migrate()
    sql = " ".join(statement for statement, _ in conn.cur.statements)
    assert "automindai_schema_migrations" in sql
    assert "automindai_memories" in sql
    assert "JSONB" in sql
    assert conn.committed and conn.closed and not conn.rolled_back


def test_upsert_uses_parameterized_sql_and_commits():
    conn = Connection()
    repository = PostgresMemoryRepository(lambda: conn)
    record = MemoryRecord.create("User prefers Russian", user_approved=True, now=100)
    repository.upsert(record)
    sql, params = conn.cur.statements[0]
    assert "ON CONFLICT" in sql
    assert "%s" in sql
    assert record.content in params
    assert conn.committed and conn.closed


def test_failed_operation_rolls_back_and_closes_connection():
    conn = Connection()

    def fail(_):
        raise RuntimeError("database unavailable")

    repository = PostgresMemoryRepository(lambda: conn)
    try:
        repository._run(fail)
    except RuntimeError:
        pass
    else:
        raise AssertionError("expected database error")
    assert conn.rolled_back and conn.closed and not conn.committed
