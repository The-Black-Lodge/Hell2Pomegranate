#!/usr/bin/perl
# Checks src/core string literals for writing-style problems. ./run-tests runs this.
use strict;
use warnings;
use File::Find qw(find);

my $repo = $ENV{REPO} // die "REPO is not set\n";
my @roots = ("$repo/src/core", "$repo/src/seams/hell2pomegranate");
my $failed = 0;

my @contractions = qw(
	can't don't won't isn't aren't doesn't didn't wasn't weren't hasn't haven't hadn't
	wouldn't shouldn't couldn't it's that's there's we're you're they're
);

sub check_file {
	my ($path) = @_;
	open my $fh, '<:raw', $path or die "cannot read $path: $!\n";
	local $/;
	my $text = <$fh>;
	close $fh;
	# Rough string-literal scan: "..." spans without nested quotes.
	while ($text =~ /"((?:\\.|[^"\\])*)"/g) {
		my $s = $1;
		if ($s =~ /\x{2014}|—/) {
			print "em dash in $path: $s\n";
			$failed = 1;
		}
		for my $c (@contractions) {
			if ($s =~ /\b\Q$c\E\b/i) {
				print "contraction '$c' in $path: $s\n";
				$failed = 1;
			}
		}
	}
}

for my $root (@roots) {
	find({
		wanted => sub {
			return unless -f $_ && /\.(c|cpp|mm|h|hpp)$/;
			check_file($File::Find::name);
		},
		no_chdir => 1,
	}, $root);
}

# Protected markers that h2macmods and tests still need.
my %need = (
	'rom: boot done' => 0,
	'rom: disabled by rom_enabled' => 0,
	'hell2pomegranate-state' => 0,
);
find({
	wanted => sub {
		return unless -f $_ && /\.(c|cpp|mm)$/;
		open my $fh, '<:raw', $File::Find::name or return;
		local $/;
		my $text = <$fh>;
		close $fh;
		for my $m (keys %need) {
			$need{$m} = 1 if index($text, $m) >= 0;
		}
	},
	no_chdir => 1,
}, "$repo/src/core");
for my $m (sort keys %need) {
	if (!$need{$m}) {
		print "missing protected marker: $m\n";
		$failed = 1;
	}
}

exit $failed;
