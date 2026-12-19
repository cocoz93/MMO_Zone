-- 게임 DB에 별도로 적용한다. 기존 캐릭터 표와 기존 실행 파일은 변경하지 않는다.
CREATE TABLE IF NOT EXISTS zone_rollout (
  id BIGINT PRIMARY KEY, revision BIGINT NOT NULL DEFAULT 1,
  source_id INT NOT NULL, target_id INT NOT NULL, active_id INT NOT NULL,
  source_build INT UNSIGNED NOT NULL, target_build INT UNSIGNED NOT NULL,
  source_boot BIGINT NOT NULL, target_boot BIGINT NOT NULL,
  protocol_id INT NOT NULL, probe_id BIGINT NOT NULL, verified BIGINT NOT NULL DEFAULT 0,
  phase INT NOT NULL DEFAULT 0, command_name VARCHAR(24) NOT NULL DEFAULT '',
  result VARCHAR(32) NOT NULL DEFAULT '', announced BIGINT NOT NULL DEFAULT 0,
  deadline BIGINT NOT NULL DEFAULT 0, remaining BIGINT NOT NULL DEFAULT 0,
  grace_ms INT NOT NULL DEFAULT 1800000, headroom INT NOT NULL DEFAULT 1,
  CHECK (source_id>0 AND target_id>0 AND source_id<>target_id),
  CHECK (source_boot>0 AND target_boot>0 AND source_boot<>target_boot),
  CHECK (active_id IN (source_id,target_id) AND grace_ms>0 AND headroom>=0)
) ENGINE=InnoDB;
CREATE TABLE IF NOT EXISTS zone_member (
  deployment BIGINT NOT NULL, node INT NOT NULL, revision BIGINT NOT NULL,
  boot BIGINT NOT NULL, build INT UNSIGNED NOT NULL, synced INT NOT NULL,
  sessions INT NOT NULL, tickets INT NOT NULL, work INT NOT NULL, capacity INT NOT NULL,
  blocked INT NOT NULL, transfers INT NOT NULL, slow INT NOT NULL,
  heartbeat DATETIME(3) NOT NULL, PRIMARY KEY(deployment,node)
) ENGINE=InnoDB;
CREATE TABLE IF NOT EXISTS zone_transfer (
  deployment BIGINT NOT NULL, wave BIGINT NOT NULL, char_id BIGINT NOT NULL,
  account_id BIGINT NOT NULL, src INT NOT NULL, dst INT NOT NULL,
  src_boot BIGINT NOT NULL, dst_boot BIGINT NOT NULL, owner_seq BIGINT NOT NULL,
  stage INT NOT NULL, started DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),
  updated DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3) ON UPDATE CURRENT_TIMESTAMP(3),
  PRIMARY KEY (deployment,wave,char_id), KEY idx_open (deployment,stage,account_id)
) ENGINE=InnoDB;
CREATE TABLE IF NOT EXISTS zone_lease (
  char_id BIGINT NOT NULL PRIMARY KEY, account_id BIGINT NOT NULL UNIQUE,
  deployment BIGINT NOT NULL, node INT NOT NULL, boot BIGINT NOT NULL,
  owner_seq BIGINT UNSIGNED NOT NULL, session_id BIGINT NOT NULL,
  KEY idx_node (deployment,node)
) ENGINE=InnoDB;
CREATE TABLE IF NOT EXISTS zone_cohort (
  deployment BIGINT NOT NULL, node INT NOT NULL, char_id BIGINT NOT NULL,
  logged_out TINYINT NOT NULL DEFAULT 0, PRIMARY KEY(deployment,node,char_id)
) ENGINE=InnoDB;
CREATE TABLE IF NOT EXISTS zone_boss_respawn (
  deployment BIGINT NOT NULL, zone_id INT NOT NULL, region_id INT NOT NULL,
  monster_id INT NOT NULL, due_ms BIGINT NOT NULL,
  PRIMARY KEY (deployment,zone_id,region_id,monster_id)
) ENGINE=InnoDB;
-- 캐릭터별로 해당 소유 순번을 끝내는 저장은 한 번이다. wave=0은 로그아웃이다.
CREATE TABLE IF NOT EXISTS zone_release (
  deployment BIGINT NOT NULL, boot BIGINT NOT NULL, char_id BIGINT NOT NULL,
  owner_seq BIGINT UNSIGNED NOT NULL, wave BIGINT NOT NULL,
  saved_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),
  PRIMARY KEY (deployment,boot,char_id,owner_seq)
) ENGINE=InnoDB;

-- 인수 뒤 스폰 전에 취소된 입장만 기록한다. 실제 퇴장 저장과 구분한다.
CREATE TABLE IF NOT EXISTS zone_entry_cancel (
  deployment BIGINT NOT NULL, wave BIGINT NOT NULL, char_id BIGINT NOT NULL,
  boot BIGINT NOT NULL, owner_seq BIGINT UNSIGNED NOT NULL,
  cancelled_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),
  PRIMARY KEY (deployment,wave,char_id,boot,owner_seq)
) ENGINE=InnoDB;

-- 기존 한 쌍의 장부는 변경하지 않는다. 한 배포의 슬롯과 계정 배정은 기동 후 변경하지 않는다.
CREATE TABLE IF NOT EXISTS zone_fleet (
  id BIGINT PRIMARY KEY, group_count INT NOT NULL, halted BOOLEAN NOT NULL DEFAULT 0,
  allow_isolation BOOLEAN NOT NULL DEFAULT 0, max_saves INT NOT NULL DEFAULT 1,
  created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),
  CHECK(group_count BETWEEN 2 AND 64 AND max_saves BETWEEN 1 AND 256)
) ENGINE=InnoDB;
CREATE TABLE IF NOT EXISTS zone_fleet_group (
  deployment BIGINT PRIMARY KEY, fleet BIGINT NOT NULL, slot INT NOT NULL,
  compatible_boot BIGINT NOT NULL DEFAULT 0, approved_boot BIGINT NOT NULL DEFAULT 0,
  UNIQUE(fleet,slot), FOREIGN KEY (fleet) REFERENCES zone_fleet(id),
  FOREIGN KEY (deployment) REFERENCES zone_rollout(id)
) ENGINE=InnoDB;

-- 이 설정이 없는 한 쌍은 기존의 한 건씩 이전을 유지한다. 배포 중에는 설정을 변경하지 않는다.
CREATE TABLE IF NOT EXISTS zone_flow (
  deployment BIGINT PRIMARY KEY, max_parallel INT NOT NULL, save_ms INT NOT NULL,
  arrival_ms INT NOT NULL, db_pending INT NOT NULL,
  FOREIGN KEY (deployment) REFERENCES zone_rollout(id),
  CHECK(max_parallel BETWEEN 1 AND 64 AND save_ms>0 AND arrival_ms>0 AND db_pending>0)
) ENGINE=InnoDB;
CREATE TABLE IF NOT EXISTS zone_pressure (
  deployment BIGINT NOT NULL, node INT NOT NULL, boot BIGINT NOT NULL,
  tick_us INT NOT NULL, save_ms INT NOT NULL, pending INT NOT NULL, arrival_ms INT NOT NULL,
  allowance INT NOT NULL, reason VARCHAR(20) NOT NULL, observed DATETIME(3) NOT NULL,
  PRIMARY KEY(deployment,node)
) ENGINE=InnoDB;

CREATE TABLE IF NOT EXISTS zone_compat (
  deployment BIGINT PRIMARY KEY, source_boot BIGINT NOT NULL, target_boot BIGINT NOT NULL,
  binary_pair CHAR(64) NOT NULL, storage_contract CHAR(64) NOT NULL,
  checked DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),
  FOREIGN KEY (deployment) REFERENCES zone_rollout(id)
) ENGINE=InnoDB;
CREATE TABLE IF NOT EXISTS zone_operation (
  request_id VARCHAR(64) PRIMARY KEY, fleet BIGINT NOT NULL, deployment BIGINT NOT NULL,
  revision BIGINT NOT NULL, actor VARCHAR(80) NOT NULL, action VARCHAR(24) NOT NULL,
  reason VARCHAR(240) NOT NULL, outcome VARCHAR(24) NOT NULL, evidence JSON NOT NULL,
  issued DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),
  KEY idx_history(fleet,issued), FOREIGN KEY (deployment) REFERENCES zone_rollout(id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- 이전 저장과 같은 트랜잭션의 확정값. 인수 시 하나의 출발지 기록과 대조한다.
CREATE TABLE IF NOT EXISTS zone_cargo (
  deployment BIGINT NOT NULL, wave BIGINT NOT NULL, char_id BIGINT NOT NULL,
  src_boot BIGINT NOT NULL, owner_seq BIGINT UNSIGNED NOT NULL,
  digest BINARY(32) NOT NULL, verified BOOLEAN NOT NULL DEFAULT 0,
  PRIMARY KEY(deployment,wave,char_id)
) ENGINE=InnoDB;

-- 기동한 프로세스가 남긴 파일 지문과 운영자가 검사한 패키지를 대조한다.
CREATE TABLE IF NOT EXISTS zone_runtime (
  deployment BIGINT NOT NULL, node INT NOT NULL, boot BIGINT NOT NULL, build INT UNSIGNED NOT NULL,
  executable CHAR(64) NOT NULL, tables_digest CHAR(64) NOT NULL, settings CHAR(64) NOT NULL,
  PRIMARY KEY(deployment,boot)
) ENGINE=InnoDB;

-- 기존 소속이 정해진 계정은 기본 분배보다 우선한다. 기동 중 변경하지 않는다.
CREATE TABLE IF NOT EXISTS zone_affinity (
  fleet BIGINT NOT NULL, account_id BIGINT NOT NULL, slot INT NOT NULL,
  PRIMARY KEY(fleet,account_id), FOREIGN KEY(fleet,slot) REFERENCES zone_fleet_group(fleet,slot)
) ENGINE=InnoDB;

-- 구버전 종료 후 다음 배포를 준비하는 순간만 추가된다. 직전 쌍의 이력을 덮지 않는다.
CREATE TABLE IF NOT EXISTS zone_cycle (
  deployment BIGINT NOT NULL, revision BIGINT NOT NULL, source_boot BIGINT NOT NULL,
  active_boot BIGINT NOT NULL, next_boot BIGINT NOT NULL, next_build INT UNSIGNED NOT NULL,
  announced BIGINT NOT NULL, targets INT NOT NULL, completed DATETIME(3) DEFAULT CURRENT_TIMESTAMP(3),
  PRIMARY KEY(deployment,revision), UNIQUE(deployment,next_boot)
) ENGINE=InnoDB;
