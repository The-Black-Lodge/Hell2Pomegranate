#!/usr/bin/perl
# Checks that the sandbox really blocks what the automatic tests must never do. ./run-tests runs this first.
use strict;
use warnings;
use Errno ();
use IO::Socket::INET ();

my $failed = 0;
sub check { my ($ok, $name) = @_; return if $ok; print "  not ok: $name\n"; $failed = 1 }

my ($run, $real) = @ENV{qw(H2_TEST_RUN REAL_HOME)};
check($run && $run =~ m{/hell2pomegranate-tests-\w+/safety\z}, 'the test has its own folder');
check($ENV{HOME} eq "$run/home", 'the home folder is in the test folder');

ok_to_write("$run/home/file");
check(!eval { ok_to_write("$ENV{REPO}/build/sandbox-check"); 1 } && $!{EPERM}, 'the repository cannot be changed');
check(!eval { ok_to_write("/private/tmp/hell2pomegranate-sandbox-check"); 1 } && $!{EPERM}, 'other folders cannot be changed');
symlink '/private/tmp', "$run/link" or check(0, 'can make a link');
check(!eval { ok_to_write("$run/link/hell2pomegranate-sandbox-check"); 1 } && $!{EPERM}, '...even through a link');

sub ok_to_write {
	my ($path) = @_;
	open my $file, '>', $path or die "Cannot write: $!\n";
	close $file;
	return 1;
}

# If a folder doesn't exist, there's nothing to read. If it does, the sandbox has to block it.
for my $path ('Application Support/Steam', 'Application Support/Supergiant Games', 'Application Support/Hell2Pomegranate',
	'Application Support/h2macmods', 'Logs/Hell2Pomegranate') {
	my $opened = opendir my $dir, "$real/Library/$path";
	check(!$opened && ($!{EPERM} || $!{ENOENT}), "cannot read Library/$path");
}

# Even a server on this Mac is blocked, with the sandbox's error instead of "connection refused".
my $server = IO::Socket::INET->new(LocalAddr => '127.0.0.1', Listen => 1, Proto => 'tcp');
check(!$server && $!{EPERM}, 'cannot start a server');
my $client = IO::Socket::INET->new(PeerAddr => '127.0.0.1', PeerPort => 9, Proto => 'tcp', Timeout => 2);
check(!$client && $!{EPERM}, 'cannot use the network');

for my $program ('/usr/bin/open', '/usr/bin/osascript') {
	my $pid = fork;
	if (!$pid) {
		open STDERR, '>', '/dev/null';
		no warnings 'exec';
		# --help only, in case the sandbox doesn't work.
		exec $program, '--help';
		exit($!{EPERM} ? 42 : 1);
	}
	waitpid $pid, 0;
	check($? >> 8 == 42, "cannot run $program");
}
exit $failed;
