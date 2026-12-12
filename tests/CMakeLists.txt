# OpenYog ctest suite (enabled from the root CMakeLists.txt). Run with
#   ctest --test-dir <build-dir> --output-on-failure
find_package(Qt6 REQUIRED COMPONENTS Test)

# Unit tests compile the module under test straight from qt/: each one is a
# self-contained .cpp with only QtCore deps, so nothing has to be carved out
# of the openyog executable into a separate library first.
function(openyog_unit_test name)
    add_executable(${name} ${name}.cpp ${ARGN})
    target_include_directories(${name} PRIVATE "${PROJECT_SOURCE_DIR}/qt")
    target_link_libraries(${name} PRIVATE Qt6::Test)
    target_compile_options(${name} PRIVATE -Wall)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

set(QT_SRC "${PROJECT_SOURCE_DIR}/qt")
openyog_unit_test(tst_sqlsplit     "${QT_SRC}/SqlSplit.cpp")
openyog_unit_test(tst_sqlformat    "${QT_SRC}/SqlFormat.cpp")
openyog_unit_test(tst_schemasql    "${QT_SRC}/SchemaSql.cpp" "${QT_SRC}/SqlSplit.cpp")
openyog_unit_test(tst_resultexport "${QT_SRC}/ResultExport.cpp")
openyog_unit_test(tst_delimitedtext "${QT_SRC}/DelimitedText.cpp" "${QT_SRC}/ResultExport.cpp")
openyog_unit_test(tst_sqlcompletion "${QT_SRC}/SqlCompletion.cpp" "${QT_SRC}/SqlSplit.cpp")
openyog_unit_test(tst_sessionstore "${QT_SRC}/SessionStore.cpp" "${QT_SRC}/PrivateFiles.cpp")
openyog_unit_test(tst_schemadiagram "${QT_SRC}/SchemaDiagram.cpp")
openyog_unit_test(tst_querybuild "${QT_SRC}/QueryBuild.cpp")
openyog_unit_test(tst_schemasync "${QT_SRC}/SchemaSync.cpp")
openyog_unit_test(tst_mongojson "${QT_SRC}/MongoJson.cpp")
# Import External Data: CSV, .xlsx and another database into real SQLite ones
openyog_unit_test(tst_externaldata "${QT_SRC}/ExternalData.cpp" "${QT_SRC}/SqlDump.cpp"
                  "${QT_SRC}/db/SqliteConnection.cpp")
target_link_libraries(tst_externaldata PRIVATE ${SQLITE3_LIBRARY} ZLIB::ZLIB)
target_include_directories(tst_externaldata PRIVATE "${SHIM_DIR}")
target_compile_definitions(tst_externaldata PRIVATE
                           FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
# the Schema Designer's canvas, through the mouse on an offscreen window
openyog_unit_test(tst_schemadesigner "${QT_SRC}/SchemaDesigner.cpp" "${QT_SRC}/DiagramItems.cpp"
                  "${QT_SRC}/SchemaDiagram.cpp")
target_link_libraries(tst_schemadesigner PRIVATE Qt6::Widgets)
set_tests_properties(tst_schemadesigner PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
# DataSync against real SQLite databases, through the app's own connection
openyog_unit_test(tst_datasync "${QT_SRC}/DataSync.cpp" "${QT_SRC}/SqlDump.cpp"
                  "${QT_SRC}/db/SqliteConnection.cpp")
target_link_libraries(tst_datasync PRIVATE ${SQLITE3_LIBRARY})
target_include_directories(tst_datasync PRIVATE "${SHIM_DIR}")
# Execute SQL Script: files run on real SQLite databases
openyog_unit_test(tst_scriptrun "${QT_SRC}/ScriptRun.cpp" "${QT_SRC}/SqlSplit.cpp"
                  "${QT_SRC}/PrivateFiles.cpp" "${QT_SRC}/db/SqliteConnection.cpp")
target_link_libraries(tst_scriptrun PRIVATE ${SQLITE3_LIBRARY})
target_include_directories(tst_scriptrun PRIVATE "${SHIM_DIR}")

# ConnectionStore against an in-memory keychain: FakeSecretStore.cpp takes
# qt/SecretStore.cpp's place, so the keychain, INI-fallback and migration
# paths all run without a real Secret Service
openyog_unit_test(tst_connectionstore FakeSecretStore.cpp "${QT_SRC}/ConnectionStore.cpp"
                  "${QT_SRC}/PrivateFiles.cpp")
target_link_libraries(tst_connectionstore PRIVATE wycore ${MARIADB_LIBRARY} ${SQLITE3_LIBRARY})
# upstream headers (Datatype.h's MSVC pragmas, wyString.h's comments) — the
# same noise wycore itself silences
target_compile_options(tst_connectionstore PRIVATE -Wno-unknown-pragmas -Wno-comment)

# wycore port checks. Exit code 3 means the MariaDB server it also probes
# (127.0.0.1:3306) isn't reachable: a skip, not a failure, on a machine or
# CI runner without one.
add_test(NAME smoketest COMMAND smoketest)
set_tests_properties(smoketest PROPERTIES SKIP_RETURN_CODE 3)

# openyog's own headless selftests (see the flag list atop qt/main.cpp): the
# ones that need no database server. XDG_CONFIG_HOME keeps them away from
# the developer's real settings and saved connections, a dead session bus
# (plus a private XDG_RUNTIME_DIR, so GLib can't fall back to the real one)
# keeps a connection they save out of the developer's keyring, and
# OPENYOG_SSH_DIR / no ssh-agent keep the SSH tests off ~/.ssh.
set(SELFTEST_RUNTIME "${CMAKE_CURRENT_BINARY_DIR}/xdg-runtime")
file(MAKE_DIRECTORY "${SELFTEST_RUNTIME}")
file(CHMOD "${SELFTEST_RUNTIME}" DIRECTORY_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
# LC_ALL: the app writes counts in the user's number format (৩, 10.000), and
# the expected output is in C's
set(SELFTEST_ENV
    "QT_QPA_PLATFORM=offscreen"
    "LC_ALL=C.UTF-8"
    "XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/xdg-config"
    "XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/xdg-data"
    "XDG_RUNTIME_DIR=${SELFTEST_RUNTIME}"
    "OPENYOG_SSH_DIR=${CMAKE_CURRENT_BINARY_DIR}/ssh"
    "SSH_AUTH_SOCK="
    "DBUS_SESSION_BUS_ADDRESS=unix:path=${SELFTEST_RUNTIME}/no-bus")
foreach(flag comptest stmtattest casetest filtertest icontest shortcuttest connmanagertest)
    add_test(NAME selftest_${flag} COMMAND openyog --${flag})
    set_tests_properties(selftest_${flag} PROPERTIES ENVIRONMENT "${SELFTEST_ENV}")
endforeach()

file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/exporttest")
add_test(NAME selftest_exporttest
         COMMAND openyog "--exporttest=${CMAKE_CURRENT_BINARY_DIR}/exporttest")
set_tests_properties(selftest_exporttest PROPERTIES ENVIRONMENT "${SELFTEST_ENV}")

# The SQLite selftests run against a database built from fixtures/ by the
# sqlite3 CLI, a fresh one per test and per run (all but --sqlitetest add
# tables of their own); without the CLI they're left out rather than failing.
find_program(SQLITE3_CLI sqlite3)
if(SQLITE3_CLI)
    foreach(flag sqlitetest sqlitecreatetabletest sqliteindextest sqlitemisctest sessiontest
                 sqliteschemanodetest)
        set(db "${CMAKE_CURRENT_BINARY_DIR}/fixture-${flag}.sqlite")
        add_test(NAME ${flag}_fixture
                 COMMAND "${CMAKE_COMMAND}" "-DSQLITE3=${SQLITE3_CLI}"
                         "-DSQL=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/sqlite_fixture.sql"
                         "-DDB=${db}" -P "${CMAKE_CURRENT_SOURCE_DIR}/make_fixture_db.cmake")
        set_tests_properties(${flag}_fixture PROPERTIES FIXTURES_SETUP ${flag}_db)

        add_test(NAME selftest_${flag} COMMAND openyog "--${flag}=${db}")
        set_tests_properties(selftest_${flag} PROPERTIES
                             FIXTURES_REQUIRED ${flag}_db
                             ENVIRONMENT "${SELFTEST_ENV}")
    endforeach()

    # SQL dump → restore keeps binary and non-ASCII data byte for byte
    set(db "${CMAKE_CURRENT_BINARY_DIR}/fixture-dump.sqlite")
    add_test(NAME dump_fixture
             COMMAND "${CMAKE_COMMAND}" "-DSQLITE3=${SQLITE3_CLI}"
                     "-DSQL=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/sqlite_fixture.sql"
                     "-DDB=${db}" -P "${CMAKE_CURRENT_SOURCE_DIR}/make_fixture_db.cmake")
    set_tests_properties(dump_fixture PROPERTIES FIXTURES_SETUP dump_db)
    add_test(NAME selftest_dump_roundtrip
             COMMAND "${CMAKE_COMMAND}" "-DOPENYOG=$<TARGET_FILE:openyog>"
                     "-DSQLITE3=${SQLITE3_CLI}" "-DSRC=${db}"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/dump-roundtrip"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/dump_roundtrip.cmake")
    set_tests_properties(selftest_dump_roundtrip PROPERTIES
                         FIXTURES_REQUIRED dump_db
                         ENVIRONMENT "${SELFTEST_ENV}")

    # Schema Designer: the fixture's tables and its foreign key, no table
    # drawn over another, and the diagram saved as an image
    set(db "${CMAKE_CURRENT_BINARY_DIR}/fixture-schemadesigner.sqlite")
    add_test(NAME schemadesigner_fixture
             COMMAND "${CMAKE_COMMAND}" "-DSQLITE3=${SQLITE3_CLI}"
                     "-DSQL=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/sqlite_fixture.sql"
                     "-DDB=${db}" -P "${CMAKE_CURRENT_SOURCE_DIR}/make_fixture_db.cmake")
    set_tests_properties(schemadesigner_fixture PROPERTIES FIXTURES_SETUP schemadesigner_db)
    add_test(NAME selftest_schemadesigner
             COMMAND openyog "--autoconnectfile=${db}"
                     "--schemadesigner=${CMAKE_CURRENT_BINARY_DIR}/schemadesigner.png"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/schemadesigner-window.png")
    set_tests_properties(selftest_schemadesigner PROPERTIES
        FIXTURES_REQUIRED schemadesigner_db
        ENVIRONMENT "${SELFTEST_ENV}"
        PASS_REGULAR_EXPRESSION "schemadesigner: database=main tables=3 links=1 overlaps=0\nschemadesigner link [^:]*: employees \\(dept_id\\) -> emp_dept \\(id\\)\nschemadesigner export: ok")
    # a double-click on the query tab strip opens one query tab, as upstream's
    # does; on a tab it opens none
    add_test(NAME selftest_tabdblclick
             COMMAND openyog "--autoconnectfile=${db}" --tabdblclick
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/tabdblclick.png")
    set_tests_properties(selftest_tabdblclick PROPERTIES
        FIXTURES_REQUIRED schemadesigner_db
        ENVIRONMENT "${SELFTEST_ENV}"
        PASS_REGULAR_EXPRESSION "tabdblclick past the tabs \\([A-Za-z]+\\): \\+1\ntabdblclick strip end \\([A-Za-z]+\\): \\+1\ntabdblclick on a tab \\(QTabBar\\): \\+0\n")
    # a relationship drawn in the designer: SQLite can't add a foreign key
    # to a table it already has (its own copy of the fixture: the test
    # creates and drops scratch tables)
    set(fkdb "${CMAKE_CURRENT_BINARY_DIR}/fixture-drawfk.sqlite")
    add_test(NAME drawfk_fixture
             COMMAND "${CMAKE_COMMAND}" "-DSQLITE3=${SQLITE3_CLI}"
                     "-DSQL=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/sqlite_fixture.sql"
                     "-DDB=${fkdb}" -P "${CMAKE_CURRENT_SOURCE_DIR}/make_fixture_db.cmake")
    set_tests_properties(drawfk_fixture PROPERTIES FIXTURES_SETUP drawfk_db)
    add_test(NAME selftest_drawfk
             COMMAND openyog "--autoconnectfile=${fkdb}" --drawfk
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/drawfk.png")
    set_tests_properties(selftest_drawfk PROPERTIES
        FIXTURES_REQUIRED drawfk_db
        ENVIRONMENT "${SELFTEST_ENV}"
        PASS_REGULAR_EXPRESSION "drawfk: refused\n"
        FAIL_REGULAR_EXPRESSION "drawfk error")
    # Import External Data, the wizard driven into new tables: a CSV file, an
    # Excel sheet and a table of the same database (its own fixture copy:
    # the tables come and go)
    set(impdb "${CMAKE_CURRENT_BINARY_DIR}/fixture-import.sqlite")
    add_test(NAME import_fixture
             COMMAND "${CMAKE_COMMAND}" "-DSQLITE3=${SQLITE3_CLI}"
                     "-DSQL=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/sqlite_fixture.sql"
                     "-DDB=${impdb}" -P "${CMAKE_CURRENT_SOURCE_DIR}/make_fixture_db.cmake")
    set_tests_properties(import_fixture PROPERTIES FIXTURES_SETUP import_db)
    add_test(NAME selftest_importexternal
             COMMAND openyog "--autoconnectfile=${impdb}"
                     "--importexternal=csv:${CMAKE_CURRENT_SOURCE_DIR}/fixtures/import_people.csv:people_csv:shot=${CMAKE_CURRENT_BINARY_DIR}/import-columns.png"
                     "--importexternal=xlsx:${CMAKE_CURRENT_SOURCE_DIR}/fixtures/import_people.xlsx:People:people_xlsx"
                     "--importexternal=db:main.employees:employees_copy"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/import.png")
    set_tests_properties(selftest_importexternal PROPERTIES
        FIXTURES_REQUIRED import_db
        ENVIRONMENT "${SELFTEST_ENV}"
        PASS_REGULAR_EXPRESSION "importexternal column: salary -> salary NUMERIC\n.*importexternal: Imported 3 rows into main\\.people_csv\\.\nimportexternal row: 1 \\| Alice \\| 5000\\.5 \\| 2024-01-15 \\| 1 \\| 0101 \\| NULL\nimportexternal row: 2 \\| [^|]+ \\| 4200 \\| 2023-06-01 10:30:00 \\| 0 \\| 0202 \\| line one\\\\r\\\\nline two\nimportexternal row: 3 \\| O\"Brien; Jr \\| 0\\.1 \\| NULL \\| 1 \\| 0303 \\| \n.*importexternal: Imported 4 rows into main\\.people_xlsx\\.\n.*importexternal row: 4 \\| NULL \\| 1500 \\| NULL \\| NULL \\| NULL\n.*importexternal: Imported 3 rows into main\\.employees_copy\\.")
    # a query's result over the row limit (10,000 by default): the first rows
    # kept, the rest counted, and the tab says so
    add_test(NAME selftest_result_row_limit
             COMMAND openyog "--autoconnectfile=${db}"
                     "--sql=WITH RECURSIVE n(x) AS (SELECT 1 UNION ALL SELECT x + 1 FROM n WHERE x < 25000) SELECT x FROM n"
                     --runagain --printresults
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/result-row-limit.png")
    set_tests_properties(selftest_result_row_limit PROPERTIES
        FIXTURES_REQUIRED schemadesigner_db
        ENVIRONMENT "${SELFTEST_ENV}"
        PASS_REGULAR_EXPRESSION "10,?000 of 25,?000 rows kept.*result tab: [^\n]*\\(first 10,?000\\)")
    # Query Builder: two tables, joined along their foreign key on their own,
    # and the SQL it writes runs (reads the same fixture, changes nothing)
    add_test(NAME selftest_querybuilder
             COMMAND openyog "--autoconnectfile=${db}"
                     "--querybuilder=employees:name,salary+emp_dept:name"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/querybuilder.png")
    set_tests_properties(selftest_querybuilder PROPERTIES
        FIXTURES_REQUIRED schemadesigner_db
        ENVIRONMENT "${SELFTEST_ENV}"
        PASS_REGULAR_EXPRESSION "FROM \"main\"\\.\"employees\"\n    INNER JOIN \"main\"\\.\"emp_dept\" ON \"emp_dept\"\\.\"id\" = \"employees\"\\.\"dept_id\"\nquerybuilder rows: 3")
    # a saved query (.oyqb) opened against the fixture: Criteria OR'd with Or,
    # a column the table doesn't have left out, and saved again unchanged
    add_test(NAME selftest_querybuilder_file
             COMMAND openyog "--autoconnectfile=${db}"
                     "--querybuilder=@${CMAKE_CURRENT_SOURCE_DIR}/fixtures/querybuilder_or.oyqb"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/querybuilder-file.png")
    set_tests_properties(selftest_querybuilder_file PROPERTIES
        FIXTURES_REQUIRED schemadesigner_db
        ENVIRONMENT "${SELFTEST_ENV}"
        PASS_REGULAR_EXPRESSION "querybuilder left out: column employees\\.retired\n.*LEFT JOIN \"main\"\\.\"emp_dept\" ON \"emp_dept\"\\.\"id\" = \"employees\"\\.\"dept_id\"\nWHERE \"employees\"\\.\"name\" LIKE 'A%'\n    OR \"employees\"\\.\"salary\" IS NULL\nORDER BY \"employees\"\\.\"name\"\nquerybuilder rows: 3\nquerybuilder saved and reopened: same sql")
else()
    message(STATUS "sqlite3 CLI not found: skipping the SQLite selftests")
endif()

# ---- Live database servers (optional) ---------------------------------------
# -DOPENYOG_TEST_MYSQL=host:port:user:password:db and/or
# -DOPENYOG_TEST_PG=host:port:user:password:db add the selftests that need a
# real server; CI runs them against throwaway service containers. Their
# fixtures DROP and recreate their own tables (PostgreSQL also creates
# <db>_other, and the dump round trips a scratch <db>_restore): never point
# these at a database that matters. The password can't contain ':'.
set(OPENYOG_TEST_MYSQL "" CACHE STRING
    "host:port:user:password:db of a throwaway MySQL/MariaDB database for live selftests")
set(OPENYOG_TEST_PG "" CACHE STRING
    "host:port:user:password:db of a throwaway PostgreSQL database for live selftests")
set(LIVE_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/live_server.cmake")

if(OPENYOG_TEST_MYSQL)
    find_program(MYSQL_CLI NAMES mariadb mysql REQUIRED)
    string(REPLACE ":" ";" my "${OPENYOG_TEST_MYSQL}")
    list(GET my 0 my_host)
    list(GET my 1 my_port)
    list(GET my 2 my_user)
    list(GET my 3 my_password)
    list(GET my 4 my_db)

    add_test(NAME mysql_fixture
             COMMAND "${CMAKE_COMMAND}" -DMODE=mysql-fixture "-DSERVER=${OPENYOG_TEST_MYSQL}"
                     "-DCLI=${MYSQL_CLI}" "-DSQL=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/mysql_fixture.sql"
                     -P "${LIVE_SCRIPT}")
    set_tests_properties(mysql_fixture PROPERTIES FIXTURES_SETUP mysql_db RESOURCE_LOCK mysql_db)

    add_test(NAME smoketest_mysql COMMAND smoketest ${my_host} ${my_user} ${my_password} ${my_port} ${my_db})
    add_test(NAME selftest_mysql_schema COMMAND openyog "--schematest=${OPENYOG_TEST_MYSQL}")
    add_test(NAME selftest_mysql_schemanode COMMAND openyog "--schemanodetest=${OPENYOG_TEST_MYSQL}")
    add_test(NAME selftest_mysql_dump_roundtrip
             COMMAND "${CMAKE_COMMAND}" -DMODE=mysql-roundtrip "-DSERVER=${OPENYOG_TEST_MYSQL}"
                     "-DCLI=${MYSQL_CLI}" "-DOPENYOG=$<TARGET_FILE:openyog>"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/mysql-roundtrip" -P "${LIVE_SCRIPT}")
    # autocomplete against the real schema: an alias's columns, a procedure
    add_test(NAME selftest_mysql_complete
             COMMAND openyog "--autoconnect=${OPENYOG_TEST_MYSQL}"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/mysql-complete.png"
                     "--completeat=SELECT * FROM employees e WHERE e." "--completeat=CALL ")
    set_tests_properties(selftest_mysql_complete PROPERTIES PASS_REGULAR_EXPRESSION
        "e\\.\\]: id \\| name \\| salary \\| city \\| dept_id \\| hired \\| photo\ncompleteat \\[CALL \\]: refresh_stats\\(")
    # a JOIN's ON: the condition its foreign key spells out
    add_test(NAME selftest_mysql_complete_join
             COMMAND openyog "--autoconnect=${OPENYOG_TEST_MYSQL}"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/mysql-complete-join.png"
                     "--completeat=SELECT * FROM employees e JOIN emp_dept d ON ")
    set_tests_properties(selftest_mysql_complete_join PROPERTIES PASS_REGULAR_EXPRESSION
        "ON \\]: d\\.id = e\\.dept_id \\|")
    add_test(NAME selftest_mysql_schemadesigner
             COMMAND openyog "--autoconnect=${OPENYOG_TEST_MYSQL}" "--schemadesigner"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/mysql-schemadesigner.png")
    set_tests_properties(selftest_mysql_schemadesigner PROPERTIES PASS_REGULAR_EXPRESSION
        "overlaps=0\n.*link fk_emp_dept: employees \\(dept_id\\) -> emp_dept \\(id\\)")
    add_test(NAME selftest_mysql_drawfk
             COMMAND openyog "--autoconnect=${OPENYOG_TEST_MYSQL}" --drawfk
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/mysql-drawfk.png")
    set_tests_properties(selftest_mysql_drawfk PROPERTIES
        PASS_REGULAR_EXPRESSION "drawfk: added\nschemadesigner link fk_oy_fk_child_parent_id: oy_fk_child \\(parent_id\\) -> oy_fk_parent \\(id\\)"
        FAIL_REGULAR_EXPRESSION "drawfk error")
    add_test(NAME selftest_mysql_querybuilder_file
             COMMAND openyog "--autoconnect=${OPENYOG_TEST_MYSQL}"
                     "--querybuilder=@${CMAKE_CURRENT_SOURCE_DIR}/fixtures/querybuilder_or.oyqb"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/mysql-querybuilder-file.png")
    set_tests_properties(selftest_mysql_querybuilder_file PROPERTIES PASS_REGULAR_EXPRESSION
        "querybuilder left out: column employees\\.retired\n.*WHERE `employees`\\.`name` LIKE 'A%'\n    OR `employees`\\.`salary` IS NULL\nORDER BY `employees`\\.`name`\nquerybuilder rows: 2\nquerybuilder saved and reopened: same sql")
    # Copy Table(s) To Different Host/Database into another database: two
    # tables with their rows, a table that is there already refused without
    # Drop, then dropped and copied as structure only
    add_test(NAME selftest_mysql_copytables
             COMMAND openyog "--autoconnect=${OPENYOG_TEST_MYSQL}"
                     "--copytables=${my_db}_copy:emp_dept,employees"
                     "--copytables=${my_db}_copy:employees"
                     "--copytables=${my_db}_copy:employees:structure:drop:cleanup"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/mysql-copytables.png")
    set_tests_properties(selftest_mysql_copytables PROPERTIES PASS_REGULAR_EXPRESSION
        "copytables: copied 2 of 2\ncopytables: ${my_db}_copy\\.emp_dept rows=as source\ncopytables: ${my_db}_copy\\.employees rows=as source\ncopytables: `employees` failed: Table 'employees' already exists\ncopytables: copied 0 of 1\n.*copytables: Copied `employees`\\.\ncopytables: copied 1 of 1\ncopytables: ${my_db}_copy\\.employees rows=0, source [1-9]")
    add_test(NAME selftest_mysql_importexternal
             COMMAND openyog "--autoconnect=${OPENYOG_TEST_MYSQL}"
                     "--importexternal=csv:${CMAKE_CURRENT_SOURCE_DIR}/fixtures/import_people.csv:people_csv"
                     "--importexternal=xlsx:${CMAKE_CURRENT_SOURCE_DIR}/fixtures/import_people.xlsx:People:people_xlsx"
                     "--importexternal=db:${my_db}.employees:employees_copy"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/mysql-import.png")
    set_tests_properties(selftest_mysql_importexternal PROPERTIES PASS_REGULAR_EXPRESSION
        "importexternal column: salary -> salary DECIMAL\\(10,2\\)\n.*importexternal column: active -> active TINYINT\\(1\\)\n.*importexternal: Imported 3 rows into ${my_db}\\.people_csv\\.\nimportexternal row: 1 \\| Alice \\| 5000\\.50 \\| 2024-01-15 00:00:00 \\| 1 \\| 0101 \\| NULL\n.*importexternal row: 3 \\| O\"Brien; Jr \\| 0\\.10 \\| NULL \\| 1 \\| 0303 \\| \n.*importexternal: Imported 4 rows into ${my_db}\\.people_xlsx\\.\n.*importexternal column: photo -> photo LONGBLOB\nimportexternal: Imported 4 rows into ${my_db}\\.employees_copy\\.\n.*importexternal row: 2 \\| Karim \\| 4200\\.00 \\| Chattogram \\| 2 \\| 2023-06-01 \\| 0x89504e4700ff")
    add_test(NAME selftest_mysql_querybuilder
             COMMAND openyog "--autoconnect=${OPENYOG_TEST_MYSQL}"
                     "--querybuilder=employees:name+emp_dept:name"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/mysql-querybuilder.png")
    set_tests_properties(selftest_mysql_querybuilder PROPERTIES PASS_REGULAR_EXPRESSION
        "FROM `${my_db}`\\.`employees`\n    INNER JOIN `${my_db}`\\.`emp_dept` ON `emp_dept`\\.`id` = `employees`\\.`dept_id`\nquerybuilder rows: 3")
    # Schema Sync: <db>_sync, a copy of the fixture with one difference of
    # each kind, brought in line with the fixture; comparing again finds none
    add_test(NAME mysql_sync_fixture
             COMMAND "${CMAKE_COMMAND}" -DMODE=mysql-fixture
                     "-DSERVER=${my_host}:${my_port}:${my_user}:${my_password}:${my_db}_sync"
                     "-DCLI=${MYSQL_CLI}"
                     "-DSQL=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/mysql_sync_target.sql"
                     -P "${LIVE_SCRIPT}")
    set_tests_properties(mysql_sync_fixture PROPERTIES FIXTURES_SETUP mysql_sync_db
                         RESOURCE_LOCK mysql_db)
    add_test(NAME selftest_mysql_schemasync
             COMMAND openyog "--autoconnect=${OPENYOG_TEST_MYSQL}"
                     "--schemasync=${my_db}:${my_db}_sync:apply"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/mysql-schemasync.png")
    set_tests_properties(selftest_mysql_schemasync PROPERTIES PASS_REGULAR_EXPRESSION "schemasync: 15 changes\n.*employees: drop column retired \\(not picked\\)\n.*legacy_notes: drop table \\(not picked\\)\n.*calc_tax: create function\n.*refresh_stats: change procedure\n.*v_employee_dept: change view\n.*trg_employees_no_negative_salary: create trigger\n.*legacy_cleanup: drop procedure \\(not picked\\)\n.*DELIMITER \\$\\$\nCREATE PROCEDURE `refresh_stats`.*schemasync after apply: 0 changes, 0 failed statements")
    # Data Sync: <db>_data, the fixture's tables with rows that differ every
    # way, brought in line with the fixture's rows; comparing again finds none
    add_test(NAME mysql_data_fixture
             COMMAND "${CMAKE_COMMAND}" -DMODE=mysql-fixture
                     "-DSERVER=${my_host}:${my_port}:${my_user}:${my_password}:${my_db}_data"
                     "-DCLI=${MYSQL_CLI}"
                     "-DSQL=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/mysql_datasync_target.sql"
                     -P "${LIVE_SCRIPT}")
    set_tests_properties(mysql_data_fixture PROPERTIES FIXTURES_SETUP mysql_data_db
                         RESOURCE_LOCK mysql_db)
    add_test(NAME selftest_mysql_datasync
             COMMAND openyog "--autoconnect=${OPENYOG_TEST_MYSQL}"
                     "--datasync=${my_db}:${my_db}_data:apply:shot=${CMAKE_CURRENT_BINARY_DIR}/mysql-datasync-dialog.png"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/mysql-datasync.png")
    set_tests_properties(selftest_mysql_datasync PROPERTIES PASS_REGULAR_EXPRESSION
        "datasync emp_dept: 0 insert, 1 update, 1 delete, 1 same\n.*datasync employees: 2 insert, 1 update, 1 delete, 1 same\n.*datasync: 6 row differences\ndatasync dialog: 2 of 2 tables differ.*\\[ \\] 1 to delete.*datasync after apply: 0 differences, 0 failed statements")
    set_tests_properties(smoketest_mysql selftest_mysql_schema selftest_mysql_dump_roundtrip
                         selftest_mysql_complete selftest_mysql_complete_join
                         selftest_mysql_schemadesigner selftest_mysql_drawfk
                         selftest_mysql_querybuilder selftest_mysql_querybuilder_file
                         selftest_mysql_importexternal
                         selftest_mysql_schemasync selftest_mysql_datasync PROPERTIES
                         FIXTURES_REQUIRED mysql_db RESOURCE_LOCK mysql_db
                         ENVIRONMENT "${SELFTEST_ENV}")
    # (after the line above, which would otherwise replace it)
    set_tests_properties(selftest_mysql_schemasync PROPERTIES
                         FIXTURES_REQUIRED "mysql_db;mysql_sync_db")
    set_tests_properties(selftest_mysql_datasync PROPERTIES
                         FIXTURES_REQUIRED "mysql_db;mysql_data_db")
endif()

if(OPENYOG_TEST_PG)
    find_program(PSQL_CLI NAMES psql REQUIRED)
    string(REPLACE ":" ";" pg "${OPENYOG_TEST_PG}")
    list(GET pg 4 pg_db)

    add_test(NAME pg_fixture
             COMMAND "${CMAKE_COMMAND}" -DMODE=pg-fixture "-DSERVER=${OPENYOG_TEST_PG}"
                     "-DCLI=${PSQL_CLI}" "-DSQL=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/pg_fixture.sql"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/pg-fixture" -P "${LIVE_SCRIPT}")
    set_tests_properties(pg_fixture PROPERTIES FIXTURES_SETUP pg_db RESOURCE_LOCK pg_db)

    add_test(NAME selftest_pg_metadata COMMAND openyog "--pgtest=${OPENYOG_TEST_PG}")
    add_test(NAME selftest_pg_schema COMMAND openyog "--pgschematest=${OPENYOG_TEST_PG}")
    add_test(NAME selftest_pg_schemanode COMMAND openyog "--pgschemanodetest=${OPENYOG_TEST_PG}")
    add_test(NAME selftest_pg_multidb
             COMMAND openyog "--autoconnectpg=${OPENYOG_TEST_PG}" "--pgmultidbtest=${pg_db}_other")
    add_test(NAME selftest_pg_dump_roundtrip
             COMMAND "${CMAKE_COMMAND}" -DMODE=pg-roundtrip "-DSERVER=${OPENYOG_TEST_PG}"
                     "-DCLI=${PSQL_CLI}" "-DOPENYOG=$<TARGET_FILE:openyog>"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/pg-roundtrip" -P "${LIVE_SCRIPT}")
    add_test(NAME selftest_pg_complete
             COMMAND openyog "--autoconnectpg=${OPENYOG_TEST_PG}"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/pg-complete.png"
                     "--completeat=SELECT * FROM v_emp" "--completeat=SELECT * FROM employees WHERE name ili")
    set_tests_properties(selftest_pg_complete PROPERTIES PASS_REGULAR_EXPRESSION
        "v_emp\\]: v_employee_dept\ncompleteat \\[[^]]*ili\\]: ILIKE")
    add_test(NAME selftest_pg_complete_join
             COMMAND openyog "--autoconnectpg=${OPENYOG_TEST_PG}"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/pg-complete-join.png"
                     "--completeat=SELECT * FROM employees e JOIN emp_dept d ON ")
    set_tests_properties(selftest_pg_complete_join PROPERTIES PASS_REGULAR_EXPRESSION
        "ON \\]: d\\.id = e\\.dept_id \\|")
    add_test(NAME selftest_pg_schemadesigner
             COMMAND openyog "--autoconnectpg=${OPENYOG_TEST_PG}" "--schemadesigner"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/pg-schemadesigner.png")
    set_tests_properties(selftest_pg_schemadesigner PROPERTIES PASS_REGULAR_EXPRESSION
        "database=public tables=[0-9]+ links=[0-9]+ overlaps=0\n.*: employees \\(dept_id\\) -> emp_dept \\(id\\)")
    add_test(NAME selftest_pg_drawfk
             COMMAND openyog "--autoconnectpg=${OPENYOG_TEST_PG}" --drawfk
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/pg-drawfk.png")
    set_tests_properties(selftest_pg_drawfk PROPERTIES
        PASS_REGULAR_EXPRESSION "drawfk: added\nschemadesigner link fk_oy_fk_child_parent_id: oy_fk_child \\(parent_id\\) -> oy_fk_parent \\(id\\)"
        FAIL_REGULAR_EXPRESSION "drawfk error")
    add_test(NAME selftest_pg_querybuilder_file
             COMMAND openyog "--autoconnectpg=${OPENYOG_TEST_PG}"
                     "--querybuilder=@${CMAKE_CURRENT_SOURCE_DIR}/fixtures/querybuilder_or.oyqb"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/pg-querybuilder-file.png")
    set_tests_properties(selftest_pg_querybuilder_file PROPERTIES PASS_REGULAR_EXPRESSION
        "querybuilder left out: column employees\\.retired\n.*WHERE \"employees\"\\.\"name\" LIKE 'A%'\n    OR \"employees\"\\.\"salary\" IS NULL\nORDER BY \"employees\"\\.\"name\"\nquerybuilder rows: 2\nquerybuilder saved and reopened: same sql")
    add_test(NAME selftest_pg_importexternal
             COMMAND openyog "--autoconnectpg=${OPENYOG_TEST_PG}"
                     "--importexternal=csv:${CMAKE_CURRENT_SOURCE_DIR}/fixtures/import_people.csv:people_csv"
                     "--importexternal=xlsx:${CMAKE_CURRENT_SOURCE_DIR}/fixtures/import_people.xlsx:People:people_xlsx"
                     "--importexternal=db:public.employees:employees_copy"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/pg-import.png")
    set_tests_properties(selftest_pg_importexternal PROPERTIES PASS_REGULAR_EXPRESSION
        "importexternal column: salary -> salary numeric\\(10,2\\)\n.*importexternal column: active -> active boolean\n.*importexternal: Imported 3 rows into public\\.people_csv\\.\nimportexternal row: 1 \\| Alice \\| 5000\\.50 \\| 2024-01-15 00:00:00 \\| t \\| 0101 \\| NULL\n.*importexternal: Imported 4 rows into public\\.people_xlsx\\.\n.*importexternal column: photo -> photo bytea\nimportexternal: Imported 4 rows into public\\.employees_copy\\.\n.*importexternal row: 2 \\| Karim \\| 4200\\.00 \\| Chattogram \\| 2 \\| 2023-06-01 \\| \\\\x89504e4700ff")
    add_test(NAME selftest_pg_querybuilder
             COMMAND openyog "--autoconnectpg=${OPENYOG_TEST_PG}"
                     "--querybuilder=employees:name+emp_dept:name"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/pg-querybuilder.png")
    set_tests_properties(selftest_pg_querybuilder PROPERTIES PASS_REGULAR_EXPRESSION
        "FROM \"public\"\\.\"employees\"\n    INNER JOIN \"public\"\\.\"emp_dept\" ON \"emp_dept\"\\.\"id\" = \"employees\"\\.\"dept_id\"\nquerybuilder rows: 3")
    # Schema Sync: the sync_target schema, a copy of the fixture with one
    # difference of each kind, brought in line with public
    add_test(NAME pg_sync_fixture
             COMMAND "${CMAKE_COMMAND}" -DMODE=pg-fixture "-DSERVER=${OPENYOG_TEST_PG}"
                     "-DCLI=${PSQL_CLI}" "-DSQL=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/pg_sync_target.sql"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/pg-sync-fixture" -P "${LIVE_SCRIPT}")
    set_tests_properties(pg_sync_fixture PROPERTIES FIXTURES_SETUP pg_sync_db
                         FIXTURES_REQUIRED pg_db RESOURCE_LOCK pg_db)
    add_test(NAME selftest_pg_schemasync
             COMMAND openyog "--autoconnectpg=${OPENYOG_TEST_PG}"
                     "--schemasync=public:sync_target:apply"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/pg-schemasync.png")
    set_tests_properties(selftest_pg_schemasync PROPERTIES PASS_REGULAR_EXPRESSION "schemasync: 14 changes\n.*employees: drop column retired \\(not picked\\)\n.*legacy_notes: drop table \\(not picked\\)\n.*trg_no_negative_salary: change function\n.*v_employee_dept: change view\n.*trg_employees_no_negative_salary: create trigger\n.*legacy_fn: drop function \\(not picked\\)\n.*schemasync after apply: 0 changes, 0 failed statements")
    # Data Sync: the datasync_target schema's rows brought in line with public's
    add_test(NAME pg_data_fixture
             COMMAND "${CMAKE_COMMAND}" -DMODE=pg-fixture "-DSERVER=${OPENYOG_TEST_PG}"
                     "-DCLI=${PSQL_CLI}"
                     "-DSQL=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/pg_datasync_target.sql"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/pg-data-fixture" -P "${LIVE_SCRIPT}")
    set_tests_properties(pg_data_fixture PROPERTIES FIXTURES_SETUP pg_data_db
                         FIXTURES_REQUIRED pg_db RESOURCE_LOCK pg_db)
    add_test(NAME selftest_pg_datasync
             COMMAND openyog "--autoconnectpg=${OPENYOG_TEST_PG}"
                     "--datasync=public:datasync_target:apply"
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/pg-datasync.png")
    set_tests_properties(selftest_pg_datasync PROPERTIES PASS_REGULAR_EXPRESSION
        "datasync emp_dept: 0 insert, 1 update, 1 delete, 1 same\n.*datasync employees: 2 insert, 1 update, 1 delete, 1 same\n.*datasync: 6 row differences\n.*datasync after apply: 0 differences, 0 failed statements")
    set_tests_properties(selftest_pg_metadata selftest_pg_schema selftest_pg_multidb
                         selftest_pg_dump_roundtrip selftest_pg_complete selftest_pg_complete_join
                         selftest_pg_schemadesigner selftest_pg_drawfk selftest_pg_querybuilder
                         selftest_pg_querybuilder_file selftest_pg_importexternal
                         selftest_pg_schemasync selftest_pg_datasync
                         PROPERTIES
                         FIXTURES_REQUIRED pg_db RESOURCE_LOCK pg_db
                         ENVIRONMENT "${SELFTEST_ENV}")
    set_tests_properties(selftest_pg_schemasync PROPERTIES FIXTURES_REQUIRED "pg_db;pg_sync_db")
    set_tests_properties(selftest_pg_datasync PROPERTIES FIXTURES_REQUIRED "pg_db;pg_data_db")
endif()

# ---- MongoDB (optional) ------------------------------------------------------
# -DOPENYOG_TEST_MONGO=host:port:user:password of a MongoDB server (the user
# defined in admin). The tests make and drop openyog_test_mongo* databases.
set(OPENYOG_TEST_MONGO "" CACHE STRING
    "host:port:user:password of a MongoDB server for the live tests")
if(OPENYOG_TEST_MONGO)
    # MongoClient and the shell notation: every type in and back, find,
    # count, aggregate, replace, delete, indexes
    add_test(NAME selftest_mongo COMMAND openyog "--mongotest=${OPENYOG_TEST_MONGO}")
    set_tests_properties(selftest_mongo PROPERTIES
        PASS_REGULAR_EXPRESSION "mongotest: [0-9]+ passed, 0 failed"
        FAIL_REGULAR_EXPRESSION "FAIL"
        RESOURCE_LOCK mongo_db ENVIRONMENT "${SELFTEST_ENV}")
    # the Mongo tab, driven like a user would: the tree, a page, a filtered
    # and sorted find and its next page, an edit that keeps the types and one
    # that tries to change the _id, insert, delete, aggregate and a command
    add_test(NAME selftest_mongo_tab
             COMMAND openyog "--autoconnectmongo=${OPENYOG_TEST_MONGO}:admin" --mongotab
                     "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/mongotab.png")
    set_tests_properties(selftest_mongo_tab PROPERTIES
        PASS_REGULAR_EXPRESSION "mongotab tree: openyog_test_mongo_ui\nmongotab tree: people \\(collection\\)\nmongotab page: 1.+4 of 4\nmongotab grid: _id \\| name \\| age \\| city \\| tags \\| visits \\| at\n.*mongotab filtered: 2 \\| [^|]+ \\| 41 ; 4 \\| Eve \\| 35 / 1.+2 of 3\nmongotab next page: 1 \\| Alice \\| 30 / 3.+3 of 3\nmongotab edit: saved \\{ _id: 2, name: \"[^\"]+\", age: 42, visits: NumberLong\\(8\\) \\}\nmongotab changed _id: the _id can't change[^\n]*\nmongotab insert: inserted, 1.+5 of 5\nmongotab delete: deleted, 1.+4 of 4\nmongotab aggregate: _id \\| n ; Dhaka \\| 1 ; Sylhet \\| 1\nmongotab command: n \\| ok ; 4 \\| 1\\.0\nmongotab bad filter: Filter: 1:13: a value expected"
        RESOURCE_LOCK mongo_db ENVIRONMENT "${SELFTEST_ENV}")
endif()

# ---- SSH tunnel (optional, on top of the live servers above) ----------------
# -DOPENYOG_TEST_SSH=host:port:user:password of an SSH server that allows
# TCP forwarding; the MySQL/PostgreSQL selftests then also run through it.
# The database as seen from that SSH host defaults to the targets above;
# -DOPENYOG_TEST_SSH_MYSQL / -DOPENYOG_TEST_SSH_PG override it (e.g. an sshd
# in a container reaching the host's servers as host.containers.internal).
set(OPENYOG_TEST_SSH "" CACHE STRING
    "host:port:user:password of an SSH server for the tunnel selftests")
set(OPENYOG_TEST_SSH_MYSQL "" CACHE STRING
    "the MySQL test database as seen from the SSH host (empty: OPENYOG_TEST_MYSQL)")
set(OPENYOG_TEST_SSH_PG "" CACHE STRING
    "the PostgreSQL test database as seen from the SSH host (empty: OPENYOG_TEST_PG)")
# (a cache default would be whatever OPENYOG_TEST_* was on the first
# configure, empty for good if that was before it was set)
set(ssh_mysql "${OPENYOG_TEST_SSH_MYSQL}")
if(NOT ssh_mysql)
    set(ssh_mysql "${OPENYOG_TEST_MYSQL}")
endif()
set(ssh_pg "${OPENYOG_TEST_SSH_PG}")
if(NOT ssh_pg)
    set(ssh_pg "${OPENYOG_TEST_PG}")
endif()
if(OPENYOG_TEST_SSH AND OPENYOG_TEST_MYSQL)
    add_test(NAME selftest_mysql_ssh
             COMMAND openyog "--autoconnect=${ssh_mysql}" "--ssh=${OPENYOG_TEST_SSH}"
                     --sshtrust "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/mysql-ssh.png"
                     "--completeat=SELECT * FROM employees e WHERE e.")
    set_tests_properties(selftest_mysql_ssh PROPERTIES
                         PASS_REGULAR_EXPRESSION "e\\.\\]: id \\| name \\| salary"
                         FIXTURES_REQUIRED mysql_db RESOURCE_LOCK mysql_db
                         ENVIRONMENT "${SELFTEST_ENV}")
endif()
if(OPENYOG_TEST_SSH AND OPENYOG_TEST_PG)
    add_test(NAME selftest_pg_ssh
             COMMAND openyog "--autoconnectpg=${ssh_pg}" "--ssh=${OPENYOG_TEST_SSH}"
                     --sshtrust "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/pg-ssh.png"
                     "--completeat=SELECT * FROM employees e JOIN emp_dept d ON ")
    set_tests_properties(selftest_pg_ssh PROPERTIES
                         PASS_REGULAR_EXPRESSION "ON \\]: d\\.id = e\\.dept_id \\|"
                         FIXTURES_REQUIRED pg_db RESOURCE_LOCK pg_db
                         ENVIRONMENT "${SELFTEST_ENV}")
endif()
