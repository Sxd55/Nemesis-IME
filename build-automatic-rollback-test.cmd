@echo off
rem Current Windows backend; original independent assertions are preserved by the fixture adapter.
call "%~dp0build-windows-tsf-test.cmd" native-automatic-learning-rollback
exit /b %errorlevel%
