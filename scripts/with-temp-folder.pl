#!/usr/bin/perl
# Usage: with-temp-folder.pl PREFIX COMMAND [ARGUMENT...]
# Makes a new private folder, runs the command with its path in H2_TEMP, and then deletes that folder. It never
# deletes a path that it was given. If the folder was replaced, moved, linked, or has a different disk mounted
# inside it, this deletes nothing. If this is stopped, the folder stays, which is safe.
use strict;
use warnings;
use Cwd ();
use File::Temp ();

my ($prefix, @command) = @ARGV;
die "usage: $0 PREFIX COMMAND [ARGUMENT...]\n" unless @command && $prefix =~ /\Ahell2pomegranate-[a-z]+\z/;

# File::Temp makes the folder. Cleanup is off: this script deletes it only after its own checks.
my $folder = File::Temp->newdir("$prefix-XXXXXXXX", TMPDIR => 1, CLEANUP => 0);
my $path   = Cwd::realpath("$folder");
my @made   = lstat "$folder";
if (!defined $path || !@made || !-d _ || $made[4] != $> || $path !~ m{/\Q$prefix\E-\w{8}\z}) {
	warn "The temporary folder is not safe. The script did not delete it.\n";
	exit 1;
}

$ENV{H2_TEMP} = $path;
system { $command[0] } @command;
my $status = $?;

my @now  = lstat "$folder";
my $same = @now && -d _ && $now[0] == $made[0] && $now[1] == $made[1] && $now[4] == $>;
my $why  = !$same                                      ? "the folder was replaced or moved"
	: (Cwd::realpath("$folder") || '') ne $path      ? "the folder path changed"
	: !tree_on_same_disk($path, $made[0])            ? "a different disk is mounted inside it"
	: !remove_same_disk($path, $made[0], $made[1])    ? "a file inside it could not be removed safely"
	:                                                  "";
if ($why) {
	warn "The temporary folder changed ($why), so the script did not delete it: $path\n";
	$status ||= 256;
}

exit($status == -1 ? 127 : $status & 127 ? 1 : $status >> 8);

# True if every real folder and file under $root is on $dev. Links are fine; their targets are not entered.
sub tree_on_same_disk {
	my ($root, $dev) = @_;
	my @stack = ($root);
	while (@stack) {
		my $dir = pop @stack;
		opendir my $dh, $dir or return 0;
		my @names = readdir $dh;
		closedir $dh;
		for my $name (@names) {
			next if $name eq '.' || $name eq '..';
			my $child = "$dir/$name";
			my @st = lstat $child or return 0;
			return 0 if $st[0] != $dev;
			# Only walk into directories that are not links.
			push @stack, $child if -d _ && !-l $child;
		}
	}
	return 1;
}

# Deletes $root only if it is still the same folder on $dev. Checks each entry again. Stops and leaves the rest if
# anything is unclear. Does not follow links: a link is unlinked, and its target is not entered.
sub remove_same_disk {
	my ($root, $dev, $ino) = @_;
	my @st = lstat $root or return 0;
	return 0 unless -d _ && !-l _ && $st[0] == $dev && $st[1] == $ino && $st[4] == $>;
	return 0 unless remove_dir_contents($root, $dev);
	@st = lstat $root or return 0;
	return 0 unless -d _ && !-l _ && $st[0] == $dev && $st[1] == $ino && $st[4] == $>;
	rmdir $root or return 0;
	return 1;
}

sub remove_dir_contents {
	my ($dir, $dev) = @_;
	opendir my $dh, $dir or return 0;
	my @names = readdir $dh;
	closedir $dh;
	for my $name (@names) {
		next if $name eq '.' || $name eq '..';
		my $child = "$dir/$name";
		my @st = lstat $child or return 0;
		return 0 if $st[0] != $dev;
		if (-l _) {
			unlink $child or return 0;
		}
		elsif (-d _) {
			# A mount is a directory with a different device ID. We already refused those above.
			return 0 unless remove_dir_contents($child, $dev);
			@st = lstat $child or return 0;
			return 0 if $st[0] != $dev || !-d _ || -l _;
			rmdir $child or return 0;
		}
		else {
			# Regular files, pipes, sockets, and device nodes on this disk: remove the directory entry only.
			unlink $child or return 0;
		}
	}
	return 1;
}
